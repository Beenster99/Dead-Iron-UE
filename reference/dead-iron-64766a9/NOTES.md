# NOTES (working memory)

Runs under `RULES.md`. Runs so far: tiers (1), parts and repair (2), restoration (3, another session), the heavy end (4, another session), and richer worlds (the owner's run 3 brief, this session; the browser-or-engine assessment is due at its end).

## Run 1 (20 Nov 2026): audit and quality tiers

- No NOTES/FEEDBACK/PLAN existed: first run. Audited the code; the summary is in `RULES.md` "The game today".
- There was no tier system. Built one (change set 106 in PROGRESS.md).
- **Decision: light = the game as it stood.** Every number was already tuned for the Quest at 72 Hz, so the light tier is exactly the current settings (a test enforces it) and the Quest sees no change. The high tier only adds.
- **Decision: tiers are drawing only.** The rule says "simpler mud and fewer physics objects" on light, but the host runs the one simulation and the dig map, solid trees and trucks are shared state; a different simulation per tier would split a mixed room. So nothing the simulation reads is in a tier (`tests/tier.test.ts` searches `src/sim`, `src/world`, `src/net` and drives a truck through mud on both tiers: identical to the byte). "Fewer trees" means fewer drawn far off, never fewer solid ones.
- **Decision: applied once, before the game's code loads** (`main.ts` → `applyTier`), so views that copy settings when built get the tier. The haze is a multiplier (`hazeScale`) applied after the biome (`world/region.ts` → `scaleHaze`), because snow has its own thicker haze.
- Owner, mid-run: check in regularly for testing; don't do a whole big task in one go. Written into RULES.md.

### Measured (headless Chromium, SwiftShader software GL, 1280x720, estate 4242 forest, standing in the barn)

| view | light draws / ktris | high draws / ktris |
|---|---|---|
| foot, N | (not captured) | 194 / 332 |
| foot, E | 160 / 251 | 219 / 377 |
| foot, S | 139 / 221 | 234 / 357 |
| 120 m up | 167 / 217 | 190 / 288 |

Frame times under SwiftShader are 160 to 260 ms on both tiers: the software renderer, not a real GPU, so they say nothing about a PC or a Quest. Real frame times must come from the owner (F3 readout's first line now names the tier).

### Tuning to try (high tier, `CONFIG.tiers.high`)
- `hazeScale` 1.5 (forest 1600 → 2400 m; camera far is 2600, so no more than ~1.6 without raising it in `App.ts`).
- `terrain.detail` finest level to 100 m; `treeRange` 720; `clutter.range` 38.
- `xr.targetFrameRate` 90 for PC VR (asked only if the headset offers it).

## Run 2 (20 Nov 2026): parts, diagnosis and repair

The owner's brief calls it "run 1"; it is the second run under RULES.md (the tiers were the first), so it is counted as run 2.

- NOTES.md, FEEDBACK.md, RULES.md and PLAN.md were only on the tiers branch (`claude/lucid-curie-uginns`), not merged into the dev branch: **merged it into this run's branch** so the rules and notes are here. So this branch carries the quality tiers too (change set 106), which the owner has not yet tested.
- FEEDBACK (check in regularly, not the whole task at once): the run is planned as eight pieces in PLAN.md; **P1 built, then a check-in**.
- **Decision: a part brings its condition, not its numbers.** A heavy starter on a Drover pulls as a Drover's does (her ring gear, her `engine.starter`); a part's tags keep the classes apart, so this is never far from true, and it keeps each kind's tuned drive. Revisit if the owner wants e.g. a bigger engine in a Ranger to make her quicker.
- **Decision: `TruckState.fit` holds only what differs** from her own part as she came (`partIn` fills in the rest), as `looks` does: the whole world goes to every player 20 times a second, and 15 slots on every truck would have been ~700 bytes each.
- **Decision: catalogue parts are places of the parts register** (a place whose id is one of her slots): they reuse all the hands, the bolts, the guide, carrying, the pallets and the board as they were. Their loose shape is cut from the drawing of the truck they came off; fitted, they are drawn as the new truck draws her own.
- The radiator became a catalogue part by its name (its place is called what the slot is called). Kept on purpose: it is P2's first step, and harmless.
- `goneAtStart` draws one roll per place in order: a new place must go at the END of a kind's list, or every wreck after it changes. The starter is last everywhere.
- **Tuning that felt right (measured, not played):** `catalogue.starter.worn` 3 was far too much (a 0.82-worn starter did not turn her at all, which reads as seized); at 1, 0.85 worn gives 85 to 104 rpm, a groan below the ~120 she needs, and 0.3 still starts her. Dealt worn 0.82 to 1.
- No vehicle is petrol yet, so plugs, distributor, coil and carburettor are in the catalogue but in no kind's slots. P4 proposes the Scout goes petrol.
- The brief's "existing fixes (water in the fuel filter, ...)": there is no water-in-the-filter fault in the game; the fuel fix is air in the line (bleed and prime). Water in the filter is planned as a new fault in P2.
- Owner's first test of P1: "no barn to buy things": about one estate in ten had no room for the barn by the yard and fell back to the shed (no board). Fixed in change set 108: the search goes further along the road, then back from it, and at worst takes the place with least in its way; estates that had a barn keep it where it was (checked against the old code). His wish: "a shop and space for parts and trucks on every map".
- P2: **decision: a fault's state stays where the model steps it.** A battery's charge, the air in the line, the stop lever's rust are `systems` quantities stepped every tick; they are listed against their part in `FAULTS` but not moved into the part's record. Properties of a part (brushes, a leak, water in the bowl) are the part's record and travel with it. Moving the batteries' charge into their record would matter only once batteries come off as parts.
- P2 tuning (measured, not played): water `missBase` 1.2 / `missLoad` 4 gives half a bowl rough-but-drives, 0.6+ catches and dies; dealt 0.72 to 1. Leak `hot` 0.004 was harsh (a radiator in about four minutes of work); 0.0025.
- A truck asleep (`Simulation.idle`) is not stepped: anything that must go on with nobody there (a leak, an open tap) has to keep her awake.
- P3: **decision: the spray is a test as well as a help** (fires a cylinder whatever the diesel does): barks and dies = fuel; nothing even on spray = turning or compression. The owner's "Easy Start" is a brand name: the game says starting spray.
- P3 tuning (measured): knock `wear` 0.01 took half an engine's compression for a six-second blast; 0.002 takes a tenth. `worn.fireRise` 1.6 with `dragLess` 0.5: every kind spins at 170 to 200 rpm worn and never fires cold at 0.55+; 0.3 also fails (not dealt). Ether `use` 0.06 a stroke: 1.5 s of spray barks for a few seconds.
- A seized engine is `?fault=seized` only until P7's crane can swap engines; its tests (and the worn one's fix) stand a new engine in the slot.
- The gauge reads only once the crank truly turns (|rpm| > 20): the crank's shiver against a seized engine read a tenth of a bar.
- Grey smoke: the smoke is one white-to-black scale (`view/exhaustSmoke.ts`); blue would need a third colour there.
- P4: **decision: the Scout is the petrol engine**, keeping her torque curve and gearing (her drive unchanged; a slow-revving petrol four is not unlike her era's). The master switch is her ignition; the stop knob is her choke.
- P4: a cold four-cylinder catching at 170 rpm is marginal: one miss in the long gap between firings stalls her. Real, and why the choke matters: modelled as cold misses that are fewer with the choke out (`coldEven` 0.3) and more if it goes in too soon (`coldThin` 1.5). A test that released the starter and pushed the choke in at the instant she caught found it.
- P4: the diesel's "air in the line" was counting a half-full carburettor bowl as air: a petrol engine has none (`airInLine` returns 0 for her).
- P4: the cracked cap dealt 0.75 to 1 never ran at all; 0.55 to 0.85 coughs, catches and dies.
- P4: no petrol sound yet (the recordings are diesels); no petrol can (the jerry can is "of fuel").
- P5: **wheels are parts of the register** (one place per wheel, at the end of each kind's list, so old wrecks deal the same), and of the catalogue (`wheel:heavy`, `wheel:light`). A wheel comes off only when it carries nothing (`wheelFree`), so the jack is needed, not a rule.
- P5: **the jack is a support force in the vehicle model** (stiff, damped, pushing up on the axle underside at full droop), not a moved truck: she stands on it as on a wheel. Its lift may go below where it was set (`under`), or letting it down could not drop her onto a drum.
- P5: **desktop's jack click:** a quick click takes it (when it is down and the wheel on and tight), a held one pumps; the hold is counted over the frames the button stays down, not the clock (headless frames of a third of a second made a quick click "long"). Which way it pumps is settled when the click goes down. VR: the trigger pumps, the grip takes.
- P5: **the jack looked at takes the click only squarely** (within 7 degrees, at its handle's end, ahead of the wheel): otherwise it stole the click from the wheel and the nuts above it.
- P5: **brakes rusted on** stay on the wheels' `seized` (the old model), listed against the rear axle in the fault table; not a part's fault yet.
- P5: the jack is not on the barn's shelves yet (every kit has one).
- P6: **a truck's class is worked out, never stored as a label**: `severityOf` is the worst `needs` of the faults she has now (and missing slot parts). `TruckState.found.cls` keeps only what she was found as, for the scouting fee.
- P6: **an estate's three jobs get three different classes** (the four shuffled by where they lie): three wrecks cannot show four classes on one estate; across seeds all four turn up (six seeds tested). A fourth job would let every estate show all four: a question for the owner.
- P6: the recovery jobs' tests run with `CONFIG.severity.estate` emptied: they test getting the trucks out, not mending them.
- P6: **the yard radio had been broken since change set 101**: a line inserted between `if (!flying) updateYard` and its `else yard.close()` shut the card each frame it opened. Found because the report needed the card.
- P6: a report locks once she is 25 m from where she was found, so the fee is for scouting, not for knowing after the repair.
- P7: **the engine is a place of every kind's register** (last in each list: `goneAtStart` rolls once per place), four mounting bolts on the block's sides, a lifting eye on top (`ENGINE_EYES`, drawn by `liftEye`), its foot height for standing it up. Its drawing is named `engine` in each engine file by `panelSince` (the block, head, sump, manifolds, and on the diesels the injection pump and injectors; the fuel filter, lift pump, starter and radiator stay on her).
- P7: **a hung load is a pendulum in the crane's own step** (`stepLoad`, called from `vehicle.ts` instead of `stepWinch`), so its pull lands on her jib's head every substep and a joined player sees it from the snapshot (`WinchState.load`). The tension is what the cable takes out of its speed each step: gravity is not added twice (it read 2 g at first).
- P7: **a load seats only while being let down** (`winchLever < 0`): otherwise the engine just lifted out of a bay was seated straight back into it the same tick (found by a cable that "would not go taut").
- P7: a person's push is `hoist.guideMost` 350 N: against a 560 kg engine on a short cable that is a few centimetres. Enough to steady it and line it up; the swing is the jib's. The owner may want it stronger.
- P7: the Ranger's engine wants her bonnet top off first (`under: ['bonnetTop']`), as her radiator does.
- P7: an ordered part too heavy for hands arrives outside the barn's open front (`heavyAt`), where a crane reaches.

## Run 3: restoration (owner, 20 Nov 2026)

- S1: **work is kept by cell, not by stroke**: a part's surface (its drawn faces, sampled at half a cell: `surfaceCells`) is cut into 4 cm cells in her design frame; a tool changes the cells within its radius. The cells are the rules (same on every tier); the drawing's 3D picture of them is per part (`view/workMask.ts`), a texel 2 cells on the light tier (the game's default) and 1 on the high tier.
- S1: **a worked part is drawn on its own**: the first touch gives it its own look (if it had none), so it gets its own mesh and paint; hinged panels (doors, bonnet panels, the lid, the tailgate) keep their closed frame (`workFrame`) so their cells stay put when they open.
- S1: the painted-over share that counts as restored is `done` 0.9 (cells hidden in seams can be missed). A wing is about 1,560 cells; a can's spray covers ~28 cells a pass.
- S1: primer and paint are on the bench too (`BENCH`), for places with no barn.
- S1 left for later: paint over rust (a bodge that bubbles back), the colour chosen for paint (it is the part's own), the brush wearing out.
- S2: **holes are cells too** (`holeCells`): 20 cm squares of the part chosen by an integer hash (the same on every machine) under its rust-through. Once a part is worked its holes are drawn from those cells (the old shader pattern, in the mesh's own frame, is switched off for it), so they move once at the first touch: accepted.
- S2: **dents stay the view's** (dealt over her body there); the sim keeps where the hammer has been (`flat` per cell) and a part's `dent` depth; the view presses each dent as deep as the beaten share of the cells round it. When a part is restored its dents are as deep as `dentOf` says.
- S2: **consumables as money**: grinding discs and welding rods charge pounds as they are used (`spend`, charged every `chargeEvery`); the cans keep their amounts. Simpler than packs to refill the tools, and it shows on the pay banner.
- S2: the workshop's three tools sit in a second row on the bench (ten things on it now).
- S3: **grime is the part's** (`FittedPart.grime`, as worn as it is until washed); the rebuild needs it under `wash.clean`. The washer is drawn by `ItemsView` wherever the bench is (barn or not), so one place for it.
- S3: **a kit's progress is kept on the kit** (`ItemState.amount`), so two people can't double it and a kit put down keeps its progress. Each step's work is capped at 0.2 s, so in the headless browser (3 frames a second) a rebuild takes longer than its time: not a fault of the game.
- S3: the Scout's carburettor became a register place (last in her list) so it can come off; a new fault, `gummedCarb` (needs 2), for it: slow to fill, misses at tick-over.
- S4: **her shell is a work target, not a register place** (`SHELL`, not in `placesOf`): it never comes off, so it has no bolts, mass or slot; `placeAt` falls back to it where no part's cells are. Its look is `looks.shell` and `ownLook` returns it: so when it is restored, every place without a look of its own is first given her old one, or it would turn fresh with her.
- S4: only her **army-painted** pieces are her shell (not the chassis-painted frame underneath, which nobody can reach to paint; it turns fresh with her look anyway). A Ranger's shell is 25,000 cells, the Thane's 81,000: `done` for it is `shellDone` 0.75.
- S4: **work over the wire as changes**, found by array identity (a cell changed is always a new array in `restore.ts`): keep it that way, or the joined players miss changes. The joined player's maps are grafted back into each snapshot by `WorkReceiver`.
- S4: the drawing learns what changed from `touchWork(map, keys)` (in `restore.ts` and `workSync.ts`): anything else that changes a work map's cells must call it, or the picture won't redraw.
- S4: the backpack's tools are one set for the whole game (one brush): the shelves' brushes and hammers are how two work at once. Per-player backpacks would be the fuller answer (not done).
- P8a: **a part's room is its lying box** (as `lieOf` lays it: thinnest way up), turned by its yaw, as an axis-aligned rectangle on her floor: simple, a little generous for a part turned at an angle. Her own load (`load`, the Ranger's) is counted piece by piece (its box would be the whole bed); her lockers only where they stand on her floor (the Carrier's hang under her deck).
- P8a: **parts slide forward** after placing, so a floor fills from the front (else the first wheel in the middle leaves no room for a second). Kit pieces and stowed supplies on a floor are not counted (they ride at their own places along her sides).
- P8a: the cargo's weight now acts at its own centre (`cargoAt`), not her middle; `own` in `stepTruck` no longer includes it (the jack's support is still by her own mass).
- P8b: **the crane takes any part with a lifting eye** (`PartPlace.eye`), not only the engine: a hook ref is `truck-<n>/<place>`. The gearbox's `under: ['engine']` makes its bolts and eye unreachable (`reachable`) with the engine in, and `seatLoads` now asks `reachable` too, so a gearbox seats only while the engine is out.
- P8b: severity of a missing slot part now goes by its own part's weight (`parts.handMost`), so a light gearbox (Scout, Wayfarer) is class 2 and a heavy one class 3; an axle (never off) stays 3.

## Run 4: the heavy end (owner, 20 Nov 2026)

Begun while run 3 (restoration) stood at its first check-in in another session; the two were merged when the owner asked for the tank to be published.

- FEEDBACK had nothing open but the standing "check in regularly": planned as five pieces H1 to H5 (PLAN.md); **H1 built, then a check-in**.
- **Decision: tracks are in the one vehicle model.** Road wheels are the existing ray-and-spring wheels; what changes is the driveline's list of spinning things (engine, left track, right track) and one steering coupling. Everything else (mud, dig map, planks, tow points, towing) works unchanged because it only knows wheels.
- **Decision: the steering is a speed difference tied to engine speed** (`steerRatio`), with the engine in the coupling. It gives the real behaviours for free: the turn on the spot in neutral, tighter in a low gear, slow at tick-over. Brake-steering (a carrier's) would be a different coupling: for H2.
- **Found by test:** with nothing tying the tracks' mean speed to anything, a turn on the spot spiralled outward (her centre of mass is not at the pivot). `trainDrag` 3000 N m cured it.
- **Tuning:** `steerRatio` 70 gave a full turn on the spot in about 17 s at 1800 rpm; the owner found it too slow, so 40 (about 9 s; `steerTorque` 110000 to hold it). `scrub` 0.5, eased by her spread, left 2 cm after a 10 s turn on grass, far too little: the scrub is no longer eased by spread, and is 1.5 with `tear` 0.16.
- **A steering bar, not two tillers**: one control, the existing `Wheel` in a bar's shape, so desktop, pad and touch steer her as they do a truck. Asked of the owner.
- H2: **a thrown track does not make her circle** on firm ground: the model showed the sideways grip of twelve road wheels (about 300 kN m to slew her) far outweighs one track's pull at a steady crawl (about 110). What she loses is her steering (the dead sprocket spins free, so the steering gear has nothing to push against) and half her brakes. Written into the fault's words and the mechanic's, instead of forcing circles.
- H2: **the walk-on needs a little accelerator**: at tick-over her automatic clutch is out. The mechanic says "a walking pace".
- H2: a track off is two more spinning things in the driveline (that side's free road wheels), not a special case: mud, marks and drag follow.
- H2: **the estate's tank is found on her own random stream and dealt apart from the three trucks' classes**, so no estate or job made before her changed (a test holds that). `wayDist` in the generator is only filled near the ways (1e6 elsewhere): her distance from the ways is measured against the ways' points.
- H2: the game's end now needs the tank home; until H3's transporter that means driving her. Asked of the owner.
- H3: **a drawbar trailer, not a fifth-wheel semi-trailer.** She stands on her own wheels, so she is an ordinary six-wheeled "truck" to the model (front axle steering to the bar, a bogie), any truck tows her, and the coupling is one stiff rod between two points. A semi-trailer would have needed mounts with no front axle and a load on the tractor's springs. Period-correct too. Asked of the owner.
- H3: **the trailer has no engine; her `engine.running` and `rpm` are the towing truck's, copied each tick**, so the winch code works unchanged (`engine.ts` returns early for a trailer).
- H3: **found by test:** a 55 t tank's whole weight at her own middle, from the first touch of the ramps, tipped the trailer over backwards. Only what has passed the top of the ramps now presses on the lorry (`vehicle.ts`, the deck's load).
- H3: `deck.stop` -3.9 put the tank over the front axle (its springs on the stops, 218 kN a wheel); -1.5 spreads her (about a third forward).
- H3: **the Colossus is data plus a drawing; no new physics.** Her cab's controls are the Ranger's layout moved bodily up and back (`moved` in `works.ts`), not redrawn: check it in the headset. On the level a Surveyor draws the loaded trailer; the Colossus is needed on a climb (test: 44 m against 24 m on the proving hill, 90 t).
- H3: firm built roads were NOT made: W3's access ratings (another session) already grade the ways for the rig; a new class of road changes every estate's ground. Asked of the owner.
- H3: **coupling by nearness** (owner, 21 Nov): done in `Simulation.step`'s trailer loop, not by an intent; the bar's length eases from where it was caught (`hitchLen`) so there is no snatch; a latch (`unhitched`) stops her coupling straight back on after the button. In a test, the `hitch` intent in the same tick as the first step COUPLES her (intents run before the loop): step once first.
- H3: tests that loop over every kind as a vehicle with an engine now use `POWERED` (`sim/specs.ts`).
- H2: the tank's faults are dealt only by `?fault=`; no estate has a tank wreck yet (second half).
- The catalogue test caps the catalogue at 30 parts ("read in one sitting"): only engine, starter and gearbox got a `tank` size.
- The estate-making severity test was at 19 s of its 20 s limit before this run: given 60 s.
- The tank has no engine place in the parts register (run 2 P7 gave every other kind one): her engine is beyond any crane in the game.

## Richer worlds (the owner's run 3 brief; 20 Nov 2026)

- FEEDBACK.md had nothing open (its items were fixed in run 2).
- **The brief assumes run 2 built "access ratings" and "a recovery plan check": it did not** (run 2 here was parts and repair). The owner: no other run is going on elsewhere. Planned as W3.
- **No game saves exist**; the wetness is world state (what a save would write). Saves are not in the brief.
- W1: **decision: two numbers are the whole map's wetness.** Rain is the same over a 3 km estate, so the ground differs only by what covers it: open ground's wetness and the forest floor's, a point's blended by its tree cover (counted on a 50 m grid). Exact for uniform rain, tiny to send 20 times a second, and the same on every machine. Hollows go to bog first because the rule softens soft ground most (`softFirst`), not by a third number.
- W1: **decision: the estate as designed is the ground at `normal` wetness (0.35)**, so with no weather (every old test) the wheels read exactly what they did: a test checks it is identical.
- W1: **decision: weather is dealt ahead from the seed** (a random number kept in the state), so the forecast is true and a joiner's is the host's. A game opens dry, so the first trip can be made before the rain.
- W1: the weather moves with the game's clock (75 s of play is an hour); a stopped clock (`?time=` fixed) stops the weather too.
- W1 tuning (measured in the tests, not played): a Ranger in four-wheel drive, high range, first, through the proving ground's soft lane for 40 s: 110 m as designed, 44 m soaked, 112 m bone dry; in low range she crawls through regardless (58 / 55 / 59 m), as she should. Heavy rain takes open ground from normal to 0.75 in about three game hours (under four minutes of play); the forest lags well behind. Drying back takes ten or more game hours in the open, far longer under the trees.
- W1: soaked firm hillside was drawn nearly all mud: `softFirst` 0.6 keeps firm ground greener (a wet firm slope 0.05 → about 0.4).
- W1: the proving ground's soft lanes are gravel (surface 1): gravel takes half the wetting (`soften.surface`), tarmac none.
- W1: fog also stops the ground's far blocks being drawn beyond what can be seen (`TerrainView.update`'s `seeTo`): fog is cheaper, not dearer.
- W1: rain is lines (one pixel wide in the headset). If it is too faint on the Quest, thin quads would be the next step.
- W1: no rain recordings: the hiss is computed noise, not listened to.
- **Other sessions were working at the same time** (run 2 P7 and P8, "run 3" restoration, "run 4" the tank): found when pushing W1. Merged; this run's change sets are renumbered after theirs (W1 is 123). They call restoration "run 3"; this one is called "richer worlds" in the docs to keep them apart.
- W2: **decision: the estates change.** The river's channel is deeper (1.1 to 1.8 m) and every track now dips to a ford where it crosses a burn: heights only, no new random numbers, so everything else on an estate stays where it was (made.test and the recovery jobs pass as before).
- W2: the river's level is read from its bed only where no track has been built over it (a track's banks filled the channel for 15 m either side and read as the bed), and taken straight through the crossings.
- W2: where a later track crosses the river on a built bank the ford comes out dry, a causeway (seed 12345 has one). W3's bridges will take those crossings.
- W2: **a truck in the river as designed does not drift**: the soft bed holds her against 0.9 m/s. In spate (2.5 times the current, half a metre deeper) she is carried off. Real enough.
- W2: buoyancy is `float` 0.45 of her weight with the body wholly under: in the river as designed (0.95 m) her wheels lose about 15 % of their load; in spate about a third.
- W2: the intake heights are the drawn ones (works.ts): the Ranger's 1.62 m, the Scout's 1.06 m. So the Scout drowns in the river in spate or with a bow wave; the Ranger only fast or in deep spate.
- W3: **decision: which crossings are bridged, and their limits, by a hash of where the crossing is**, not the random stream: nothing else on an estate moves. About 60 % of river crossings; limits 7.5, 18, 40 and 80 t (a Ranger 7 t, a Surveyor or Carrier about 10, the Drover 17.5, the tank 55).
- W3: **a bridge's deck rides the same path as a laid plank** (the wheels read the highest of ground, plank and deck): no new physics, and its load is the wheels' own loads, so a lorry's cargo and a truck half on it count as they should.
- W3: the deck's ends had a 30 cm step where the open channel's last grid cell met the built track's: decks now land 3 m onto the track.
- W3: **decision: an old ford beside every bridge** (real ground, a way down and up), because the plan check found tanks with no way past a weak bridge. Many Highland bridges have one. It also gives every crossing two ways.
- W3: the plan check found two real faults in the generator: a side burn's level carried from far upstream to its confluence (4 m over the ground), and a tank placed in a crater's tarn (7 m under). Both fixed.
- W3: **ratings never give away the class of job**: before a report, the line says only how hard she is to reach.
- W3: the ratings' numbers (`CONFIG.access`) are judgement, not measured from driving: the owner's playtests should set them. The rating says how hard, never "not allowed".
- W3: working out a line takes 20 to 120 ms (the cross-country grid is the dear part), so the radio and board work out one every quarter second and show the last meanwhile.
- W4: **decision: a country is data over the generator's settings**, as forest and snow were: every new knob (`landforms.kinds`, `hazards.order`, `camp`, `sea`) defaults to what forest estates had, so forest estates are unchanged.
- W4: **the "materials" (peat, silt, rock, sand) are the wheels' ground numbers per country** (`biomes.<id>.mud`), one material to an estate (mixed with a second country's at half). Different materials in different places on one estate would need the softness map to carry a material too: not done.
- W4: **decision: "mix" mixes a second country's GROUND (mud, softness, trees' cover, hazards), not its look.** Colours are not numbers that average well, and a moor coloured half like a quarry would read as neither.
- W4: **decision: by the estate number, the country goes in turn** (`seed % 6`): a hash gave only four countries in ten numbers; in turn, neighbouring numbers always differ.
- W4: `made.trees.cover` is the share of ground near the tracks left BARE (I had it backwards at first: the moor came out wooded).
- W4: the sea is cut along the east edge (where the river runs out), not "the lowest ground": capped below every track, the lowest ground gave 0 to 2 % sea. Tracks are kept at their height and run out over the sands as causeways.
- W4: the old camp failed to find a site on 2 estates in 5 at first (too steep): it levels a wider rise now (6 m) and tries 900 places.
- W4: the valley's river had to be made a real river (half-width 14 m channel, 1.5 m deep) to differ from the forest's measurably; it also looks it.
- W5: **decision: the story wrecks are NEW jobs, not moved old ones**, dealt apart and after the others (like the tank), so the first three trucks' classes and places are as they were. An estate now has six trucks in trouble (lost, bogged, rolled, tank, depot, river): every class turns up on every estate.
- W5: the old road had to be allowed short (20 m on): the tracks follow the river, so most of it lies within 70 m of one.
- W5: the field gate's intent is `fieldGate`: `gate` was already the tailgate's (the fleet test caught it).
- W5: **I put a line between an `if` and its `else` again** (the field gate's, after the shop's): the same slip change set 113 found for the yard radio. Caught by reading; each now has its own line.
- W5: a scripted desktop click is `app.setMouse(true)` (the button is a word, `'left'`: a 0 is read as the right button).
- W6: the owner (21 Nov): **don't change the roads for now**, he will test before deciding. W6 touches only drawing.
- W6: measured (light tier, SwiftShader, so draws and triangles only): before, the busiest views were 290 to 315 draws and up to 374k triangles (forest, by a bridge); run 1's barn was 140 to 230. Most of the rise since run 1 is the new things on the estates and in the barn (mine: bridges about ten draws each; other sessions': the workshop sheets, 24 pieces; the stands). After W6: see PROGRESS change set 141.
- W6: one draw per frame per truck went on her exhaust smoke and one on her steam, puffs or none: with six wrecks on an estate that was twelve draws for nothing. Now drawn only with a puff in the air.
- W6: "chunk streaming": a 3 km estate's data is all in memory (its heights are about 6 MB); what costs on the Quest is drawing, and the ground is already drawn in tiles by distance, the plantation in tiles cut off at `treeRange`, bushes and clutter by range. So nothing is streamed; the far things are simply not drawn. A larger world would need streaming.

## The browser-or-engine assessment (RULES.md, due at the end of the richer-worlds run; 21 Nov 2026)

**1. Does the high tier on PC still look and run well with the richer worlds?** Not measured on a real PC from here: a session has only a software renderer. By the numbers: the busiest views draw about 240 to 300 times a frame with 300 to 450 thousand triangles on the high tier. A mid-range PC's graphics card draws that easily; the browser's own cost per draw (WebGL) is the likelier limit, a few milliseconds at this count. **I expect it to run well, but the owner's PC frame rate is the real answer**: the frame-rate check (yard radio) on the high tier gives it in a minute.

**2. Is keeping the light tier holding the PC version back?** **In looks, yes, somewhat; in play, no.** The rules (one game, the same simulation everywhere) are right and cost nothing. But every look was designed to the Quest's budget: flat low-poly shapes, the cel look's flat light, **no real-time shadows** (the biggest thing a PC would show), short draw distances lifted only modestly on high, no post-processing (bloom, ambient shading, depth of field). The high tier only draws more and farther, not better. A PC-only tier of shadows and finer materials is possible in the browser (Three.js does them) and is the next step if the owner wants PC to look its best: no engine needed for that.

**3. Anything wanted on PC that the browser cannot do?** Nothing the owner has asked for so far is impossible in the browser. The real limits, in order of how soon they may bite:
- **The simulation runs on the same thread as the drawing.** Six or more trucks in trouble plus the players' trucks, each stepped 240 times a second, all share one thread with the picture. Trucks asleep cost nothing, but a busy co-op recovery (three trucks winching, a tank, a trailer) could make frame hitches. Fixable in the browser (the simulation moved into a Web Worker), not a reason to change engine.
- **Saving a game** (none yet): fine in the browser (IndexedDB).
- **Selling on Steam** would need the game wrapped (Electron or similar): possible, some work.
- **Top-end graphics** (ray tracing, high-end PC VR effects) are out of reach in WebGL. Not something the game's look calls for.

**My verdict:** no real problem yet that needs a split or an engine. Two things to watch: the high tier's looks (add PC shadows and finer materials when wanted) and the simulation's share of the frame in busy co-op (move it to a worker when hitches show). The owner's frame rates from the check, on the Quest and on a PC, will confirm or overturn this.
- W2: the water's level and current come from the NEAREST stretch of burn (at a bend the highest one was taken at first, and its current with it).

## Snorkels (owner, 21 Nov 2026)

A snorkel as an add-on part, one for each kind: the cars' up the windscreen pillar to the roof, the lorries' a short riser with a funnel or mushroom beside the bonnet; sold at the board; the engine drowns only when the water is over the snorkel; always black plastic, so it never rusts. Built: change set 150.

## Self-rescue for the scouts (owner, 21 Nov 2026)

- R1, the hand winch: a lever puller is modelled as a wire that only pulls, shortened by swings, and **force-limited** (a swing draws in only as far as `rated`), not as a winch with a motor. That is what makes "a person on the lever" decide: no rule says who can be righted.
- Measured (proving ground, hard standing): a Scout on her side rights at about 5 kN on her top side rail; a Ranger holds to about 20 kN and slides at 30. With `rated` 16 kN one person rights a Scout and not a Ranger.
- **The body had no static friction** before this (a drag only, 20000 N per m/s a point): any slow steady pull slid a truck on her side. A drag scaled by her mass (40 per kg) shook a grounded truck on the estate's hill (`madeDrive` test: the lost truck crept 0.4 m); a stiff spring to where each point took hold (`body.grip` 150 N/m per kg), capped at `mu`, passed everything.
- Desktop: a piece taken while the mouse is up is put straight down (hold the mouse to carry). Scripts must `setMouse(true)` before `kitTake`.
- R2 (the lifting bag): the owner chose the exhaust (22 Nov). It was: how it fills. A real exhaust jack takes a running engine's exhaust; a Scout on her side may not run (and in the model nothing stops an engine on her side yet). Options: her own or a mate's tailpipe; a bottle of air; the foot pump (realistically far too slow).
- R2: the bag's force is pressure x the squashed tube's flat. Laid flat under a Scout's side, she rights from anywhere between her middle and her roof edge (once she lies flat on her tyres); the push grows slowly with the gas, so no launch. A Ranger lifts about 25 kN's worth and stops.
- R2: **a truck on her side crept**: she rested at the 75-degree cut-off on her lower tyres' springs, pointing sideways. Raising the cut-off to 63 degrees alone made a Scout roll back onto her wheels by herself (her body points are inside her tyres). Tyre faces as contacts past the cut-off fixed both. The rolled job's winch on her low side rail then stalls at 56 degrees: hooked by her roof rail she rights (test changed to that).
- Headless: the yard's start Ranger with `?fault=none` still needs `stop` 0 and `?wear=0` to start in a script.

## Soft body (owner, 22 Nov 2026; change set 170)

- Owner: "soft body physics for one of the vehicles as a test. Fixed timestep, a few hundred to a couple of thousand bodies, sleep anything untouched." Asked: approach (soft shell on the rigid core, recommended), vehicle (Scout), switch (owner chose always on for her).
- **Decision: a shell, not a whole node-and-beam truck.** Wheels, driveline, winch, decks, cranes, water all assume a rigid chassis. The shell bends; her chassis carries the rest.
- **Decision: her bent shape is state, her live nodes the host's.** `TruckState.soft` is the shape (mm ints, only moved nodes), sent only on change (`net/softSync.ts`). A joiner steps nothing.
- **What failed, in order (each threw her across the field or shook her apart):**
  1. The spring's pull on her chassis measured against her home at the step's START while the node had moved through the step: a lag of v·dt, felt as a damper c = k·dt per node; with 781 nodes on a 600 kg·m² roll inertia, c·dt/I passed 2. Fixed: the home at the step's end.
  2. Beams at compliance 2e-6 with two passes did not settle, and the leftover went into her chassis (stable at 6 passes). Fixed: 3e-5 (no stiffer than ~1e-5 at two passes).
  3. Partial patches awake still unstable with light damping: edge damp 500 → 2000, k 180000 → 120000.
  4. **Force from nowhere**: the pull on her chassis worked out from the node's FINAL place (after the beams moved it), while the node itself felt its spring before; with edge and panel springs of different k, a beam's equal-and-opposite nudge became an unequal pull: a steady 29 kN lifting her with nothing touching. Also a force cap (on her chassis only) did the same once a home reached `room`.
  5. **Light node between heavy chassis and ground**: projecting nodes out of the ground after the step, the ground's push never reached her (her chassis only got k/(1 + dt²k/m), about a seventh); she sank onto her hard stops. Fixed: the ground is a stiff one-sided spring in each node's implicit solve, and her chassis gets the node's change of momentum less the ground's push (momentum exact).
  6. A truck made with her shell in a bank (river) was kicked upright by the stiff ground spring: eased in over `settle`, and the push reckoned on at most 5 cm of depth.
- Tuning measured (proving ground): side 30 cm → 1.2 cm bent, 2.5 m → 4 cm; roof 30 cm → under 1 cm, 2.5 m → about 8 cm; truck into a truck at 8 m/s → front pushed in. Cost: ~0.8 ms a tick with ~250 nodes stepped (Node on this machine); asleep, about nothing.
- Headless: a standing truck the game has put to sleep (`Simulation.still`) is not stepped even when you move her: `sim.still.set(id, 0)` in a script that holds and drops her.
- Change set 173: the hammer works on `t.soft` directly (state, not the live nodes): simplest, synced for free, and the host's live shell rebuilds from it. Reach 16 cm because the hammer's own 6 cm is less than the nodes' 14 cm spacing.
- Headless: `pkill -f vite` to stop the dev server also kills a running vitest. Use `pkill -f 'vite --'` or stop the dev server another way.
- Change set 174: the Quest stall getting out after a long roll was the redraw (1 s here: refine took 16k points to 223k). Adaptive cutting by the bend's sag (1 cm) and a per-frame job (3 ms). Generators (`function*`, `yield*`) made the long cutting resumable with little change; yields inside the recursive split, not just per triangle (one face can be cut thousands of times).

## Soft body on every kind (change set 177)

- **Decision: scale, don't tune per kind.** Every per-node number is the Scout's times her nodes' mass over the Scout's (`tunedOf`); compliance the inverse. Same k/m per node keeps the step's stability; same force per unit of her weight keeps the shell carrying her.
- **What broke on the big trucks** (all fixed; PROGRESS.md 177 has the list): rolling off a slope on her side (the shell's lower edge at her centre of mass's height: rigid points below the shell kept, tyre faces out to the shell's side); sheet dragging touching nodes (friction again after the beams); over-strong pinning bending roofs (yield along the surface `shear` 4 times); the posts of other trucks shoving her (shell meets them only in a crash); a wreck in a burn never sleeping (shell only near a player); a crunch a tick (one per `crunchGap`).
- **Measured cost while driving** on a made estate: before the fixes the shell's checks doubled a bridge drive's time with nothing awake (trees and all the estate's gate posts checked patch by patch, four times a tick); now once a tick, only what could reach her.
- A test with no player poses (all the tests) counts every truck as near: the estate's wrecks' shells step in the tests as they would with a player beside each.


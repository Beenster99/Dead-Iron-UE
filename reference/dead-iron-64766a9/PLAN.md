# PLAN

## The plan board (owner, 23 Nov 2026: "a top-down view of the site ... sketch on it ... in multiplayer")

The plan is `docs/PLAN_BOARD_PLAN.md`: PB1 (a board rolled out at a site, the drone's photo from above, drawn on by everyone) **built, change set 202**: waiting on the owner's test. Then PB2 (the plan laid on the ground itself), PB3 (stamps, and how far each truck's cable reaches), PB4 (the mechanic's eye on the plan), PB5 (block and tackle on the Drover's jib), PB6 (plans kept with the job).

## The field generator (owner, 23 Nov 2026: "a new transportable equipment, which is a generator")

The plan is `docs/GENERATOR_PLAN.md`: a fuelled welder-generator carried on the trucks, its own small engine and faults mended in the field, powering the welder (and grinder, battery charger, work lamp) away from the barn. Stages GE1 (the machine and running it) to GE4. Not built. The owner's answers (23 Nov): diesel, the heavy welder-set, on a wheeled frame pushed by hand, GE2 powers the welder, battery charger and work lamp. GE1 built (change set 197): waiting on the owner's test; then GE2.

## Multiplayer bugs (owner, 22 Nov 2026: "do an audit on the MP bugs and come up with a plan to fix")

The audit and the plan: `docs/MP_BUGS_PLAN.md`. Four bugs (one set of tools for everyone; the bonnet swinging back for a joined player; a truck vanishing for a joined player in mud; a right-click that froze the game), and five pieces, M1 (a safety net: no frozen games) to M5 (a set of tools each). **All built** (change sets 190 to 193); the right-click crash and the vanishing truck were not reproduced, and now report in words.

## Engine swaps (owner, 22 Nov 2026: "make her a diesel like the Land Cruiser, and do the prep for engine swaps")

**Prep built (change set 188):** an engine part carries its design (`FittedPart.make`); a truck runs on the design in her engine slot (`specOf(t)`: its numbers, fuel, and the slots that go with it); an engine taken out keeps its design; the petrol four is kept as a design of its own (`CONFIG.engines.petrolFour`) and runs in a Scout in the tests. In play nothing changes yet: the slot's tags keep each kind to her own fuel.

The rest, in testable pieces:

| | Piece | What the owner can test |
|---|---|---|
| E1 | **A swapped engine is drawn.** Each design's engine drawn as a part of its own (its block and its worked parts: injectors or plugs, pump or carburettor), put in her bay in place of her own; the parts register's places for its parts (plugs, distributor, coil, carburettor) go with it. | Crane a Wayfarer's V8 into a Scout and see a V8 in her bay. |
| E2 | **What fits.** Engine slots by size (mounts, bell housing) not fuel: `engine light` for the Scout and the Wayfarer; the board sells engines by design, not by tags; a petrol four for sale. | Buy the petrol four, crane it into a Scout: a petrol Scout, choke and spark tester again. |
| E3 | **What goes with it.** Her dash (rev counter, choke or stop label) and her sound follow the engine in her; her gearing stays hers (so a big engine in a small truck is quick, and a small one in a heavy truck crawls). | Drive a swapped truck: her rev counter, her knob, her voice. |

## Rescue kit made easier (owner, 22 Nov 2026: "rescue equipment is still hard to use")

The plan is `docs/RESCUE_KIT_EASE_PLAN.md`. The owner: getting it out of the truck is the hardest, so K2 first. **Built (change set 185): her kit in the Tab panel and the VR ring, Q back on her, the click to the kit looked at.** Waiting on the owner's test; then pack up, then K1. **Section 6 (23 Nov): everything you carry, one way** (five categories by use, one way to store, one set of buttons, the Ranger's bed): stages I1 to I4; the owner's answers are in (6.7: set down by looking at the ground and clicking, the foot pump on the belt, the Ranger's box and rope gone, the batteries a part, no hand torch). **I1 built (change set 199); I2 built (change set 205)**, but for the batteries as a real part and her stores in the VR ring; **I3 built (change set 216)**; **I4 built (change set 219)**; waiting on the owner's test. Four check-ins: **K1** one way to rig (every end carried, targets ringed and named, click / trigger to put on, letting go only drops, a reason for every refusal); **K2** her kit in the Tab panel and the VR ring, Q / B back on the truck, pack up; **K3** a guide for every job, the line shown before it is made, the tree in line, recovery sheets, the mechanic's recovery advice; **K4** a line-pull dial, strain seen and heard, perhaps a wander lead.

## Soft body test (owner, 22 Nov 2026; change set 170)

Built: the Scout's shell as a soft body (sim/softBody.ts). Waiting on the owner's playtest (feel of the crumpling, the frame rate on the Quest while she tumbles). Change set 173: the hammer beats them out; 174 no stall; 177 every kind but the tank. Next if wanted: another truck bent by her; what lies on her roof lowered with it; other kinds; a whole node-and-beam truck only after that.

## UX clean-up (owner, 22 Nov 2026: "UX clean up and refactor"; the controls plan's things that were lost)

From docs/CONTROLS_PLAN.md, in two testable pieces:

| | Piece | What the owner can test |
|---|---|---|
| **U1** | **Controls and the menu.** The keyboard as the popular games have it; VR Y the menu, A the handbrake in the seat, B put away on foot; the mechanic, the readout and help off their buttons onto the menu; the menu's settings and debug pages; F1 by where you are; keys read from one table everywhere (prompts, help, touch buttons). **Built: change set 160.** | Every key in the seat and on foot; the menu on N / Y / Menu. |
| **U2** | **The inventory with sizes and pictures.** **Built: change set 167** (the VR ring's weight not yet). Small / medium / large by size and weight; the belt of 8 small things (the hot bar), the backpack to 15 kg, large things in the hands only and slower to carry; Tab shows pictures made from the 3D models; VR ring as belt and backpack rows. | Carry a jerry can (slow, one at a time); fill the belt and pack; the Tab picture. |

## Self-rescue for the scouts (owner, 21 Nov 2026)

"The scouts should be as independent as possible. They should be able to rescue themselves, not the trucks necessarily": a truck on her side still needs another truck; a light 4x4 should be able to right herself and get herself out with what she carries. Two pieces of kit, each its own check-in:

| | Piece | What the owner can test |
|---|---|---|
| **R1** | **The hand winch** (`sim/handWinch.ts`, `CONFIG.kit.puller`): a lever-worked wire-rope puller slung round a tree or post, its hook on any of a truck's tow points (her roof rails too). Each swing of the long lever draws in 5 cm, but only as far as a person on the lever can pull (1.6 t); the short lever lets out. Physics decides: it rights a Scout on her side, not a Ranger. The Scout carries one; the barn sells them. | Roll a Scout, sling the winch round a tree on her underside's side, hook her top rail, work the lever until she drops back on her wheels. Try the same on a Ranger. |
| R2 | **The lifting bag** (an exhaust-jack style air bag): laid flat under her body where it is off the ground, its hose on a running engine's tailpipe; it fills, its pressure on what of her is over it lifts that side; as it rises its contact shrinks (a squashed tube's), so how high and how hard it lifts is the gas's and the bag's shape, not a script. For righting a light truck or lifting a corner out of a rut. | Bag under a Scout on her side, hose on her own pipe (or a mate's), watch her rise and tip over onto her wheels. |

## R1 checklist

- [x] `sim/handWinch.ts`: sling, hook, a lever's swing (limited to `rated`), the wire's pull each tick, parting over `strength`; `TruckState.haul` in the vehicle model; a hauled truck does not sleep; let go when her truck is brought back to the yard
- [x] Found and fixed: a truck's body scraping on the ground had almost no grip at a slow steady pull (a 7 t Ranger on her side dragged 7 m by 9 kN): `body.creep`, by her mass
- [x] Tests (`tests/handWinch.test.ts`): rights a Scout; will not right a Ranger; lets out; the hook off; reach and one to a tree
- [x] Hands: VR (trigger at a tree slings it, at a tow point hooks it; grip a lever's end and swing it), desktop (let go at a tree; click a tow point; hold left click on a lever); drawn (`view/kitView.ts`)
- [x] The Scout's loadout; the barn's wall (HAND WINCH tag); the board's kit names
- [x] Pictures in headless Chromium (desktop: the whole job on a Scout); build
- [ ] VR in the emulator (not done)
- [x] PROGRESS (change set 159), README, CLAUDE.md, NOTES
- [x] **Check-in:** the owner asked for it live (22 Nov 2026) and the bag filled by the exhaust

## R2 checklist

- [x] `sim/liftBag.ts`: gas, the squashed tube, the exhaust, the relief valve, letting down, the push on her body's box; tests
- [x] Found and fixed: a truck on her side crept on her lower tyres' springs; tyre faces as contacts (the rolled job is now winched by her roof rail)
- [x] Hands and drawing, the Scout's loadout, the barn's peg
- [x] Desktop in headless Chromium (she rights in about 10 s on a Ranger's exhaust)
- [ ] VR in the emulator (not done)
- [x] PROGRESS (change set 163), README, CLAUDE.md, NOTES
- [ ] **Check-in**

## Next asked for: dynamic damage (owner, 21 Nov 2026)

"I just rolled down a huge hill and want to see crumpled body panels after such a fall." The plan is `docs/DAMAGE_PLAN.md`: hits found by the model from a damage skin and an energy rule (DD1), dents kept in the world state and drawn crumpled (DD2), what a hit breaks (DD3), straightening (DD4), tuning and the Quest (DD5). The owner (22 Nov 2026): somewhat forgiving dents; in VR the outside cannot be seen from the cab and a stutter mid-tumble goes unseen; dents and crumples first. **DD1 and DD2 built (change set 162).** Next if wanted: DD3, what a hit breaks.

## The richer-worlds run (the owner's "run 3" brief, 20 Nov 2026; begun in this session while run 3 restoration and run 4 went on in others)

Make each seeded world feel like a distinct place to explore: more variety of scenery, water that matters, places worth finding; keep the expedition rules and the Quest's budget.

**Done when** (the owner's definition):
- at least five biomes, and ten seeds make worlds that look and play clearly differently;
- fords, deep water and weight-limited bridges work and change the recovery planning;
- rain makes the whole map visibly muddier over time, raises fords and lowers access ratings, and the ground dries out again afterwards;
- every wreck in 50 generated worlds still has a valid recovery plan (in the wettest weather a world can have);
- every biome holds the Quest's frame rate in its busiest scene (the owner's measurement on the headset).

**Found at the start (20 Nov 2026):** the brief builds on "access ratings" and "the recovery plan check from run 2". **Neither exists**: run 2 here was parts, diagnosis and repair (and stopped at P6, with P7 the engine swap by crane and P8 carrying and the shop not built). The owner confirmed no other run is going on elsewhere. So this run builds them (piece W3), as the owner's design principle in RULES.md has them: an access rating says how hard a recovery is, never whether it is allowed.

**There is no save of a game** (only settings are kept between visits). "Kept in saves": the wetness is in the world state, which is all a save would need to write; a save itself is not in this run's brief and is not built.

**How:** in testable pieces, a check-in after each (RULES.md).

| | Piece | What the owner can test at its check-in |
|---|---|---|
| **W1** | **Weather and wet ground.** Spells of dry, showers, steady rain, heavy rain and fog, dealt from the seed by difficulty (settled, changeable, wet: the first page); the ground's wetness (open, and under the trees) in the world state, synced; rain softens the ground everywhere (the mud model reads it), drying after, the open faster; burns and tarns rise; the forecast on the yard radio; rain, fog, grey sky, wet and dry ground, risen water drawn; the light tier has fewer streaks. | Drive the same soft stretch dry and after an hour of rain; watch the burns rise; plan from the forecast. |
| W2 | **Water with depth.** Rivers carved with real depth and current, fords marked where tracks cross; water on the vehicle (buoyancy and drag on her body, current pushing her); wading depth per kind; **water in the engine** (through the air intake: a hydraulically locked engine, a fault on the engine part, run 2's fault model); `waterAt(x, z)`: surface, depth, current, for run 4's amphibians. | Ford a burn in a dry spell and after rain; drown an engine; get her out. |
| W3 | **Bridges, access ratings and the recovery plan check.** Bridges where tracks cross rivers, each with a weight limit (a deck that fails under too much: physics, not a rule); an access rating per wreck from the route to her (grade, wetness, fords' depth, bridges' limits against each kind's weight); the plan check: for each wreck, some way home with the trucks the shop sells (drive, tow, carry, winch) rated, never refused. Test: 50 worlds at the wettest weather. | The board's jobs page shows each job's rating and what lowers it; take a heavy truck to a light bridge. |
| W4 | **Biomes.** Moorland (peat), river valley, old quarry (rock, spoil, benches), abandoned military base (concrete, huts, fences), coastal strip (sand, dunes, the sea), with forest and snow: seven. Each changes the ground's materials (mud, rock, sand, peat in the mud model), the plants, the hazards and the tracks' look; a seed may choose or mix two. | Ten seeds, clearly different places. |
| W5 | **Places and wrecks with a story.** Ruins, old depots, viewpoints, collapsed bridges, gated old roads along the tracks, on the map; wrecks placed where they tell a story (off a bridge, left at a depot). | Explore a few estates for what is out there. |
| W6 | **Performance.** Instancing and level of detail for the new things, streaming by chunks where the world needs it; an on-device readout that names the biome and the busiest things drawn, to check every biome on the Quest. The browser-or-engine assessment in NOTES.md. | Every biome's busiest place, on the headset, with the readout. |

The order may change as the owner tests.

## W1 checklist

- [x] `sim/weather.ts`, `CONFIG.weather`: spells by difficulty, wetness open and under the trees, the spate; `WorldState.weather`
- [x] The mud model reads wet ground (`groundSoftness`: the wheels, the planks); exactly the old ground with no weather (the old tests unchanged)
- [x] The burns and tarns rise and spread (`sim/water.ts`)
- [x] Drawn: rain (`view/rainView.ts`, one draw call, tiered), grey sky and clouds, fog (the ground beyond it not drawn), wet and dry ground in the ground's shader, risen water; rain's sound; snow in the snow country
- [x] The first page's Weather (difficulty), `?weather=`, `?sky=`; the yard radio's forecast; the readout's weather line
- [x] Tests (`tests/weather.test.ts`; the spate in `water.test.ts`; co-op in `multiplayer.test.ts`); build; pictures
- [x] PROGRESS (change set 123), README, NOTES, CLAUDE.md
- [x] **Check-in:** the owner asked for it to be pushed live and W2 started (21 Nov 2026); live after merging the dev branch's newer work (change set numbers renumbered: W1 is 123)

## W2 checklist

- [x] Deeper river channels (`made.ground.bedMain` 1.1 to 1.8 m), the water's own level along each burn (`Region.streams[].surface`, `depth`, `current`)
- [x] Fords: tracks go down to the bed where they cross a burn (`made.water.ford`, `fordGrade`); `Region.fords`; the river's fords on the map; banded depth posts (`view/fordView.ts`)
- [x] `waterAt(x, z)`: surface, depth, current (faster in spate): for run 4's amphibians
- [x] Water on the vehicle: buoyancy, drag against the current (`truck.water`), the bow wave
- [x] A drowned engine (`engine.drown`, engine part fault `water`): locked; a bent rod if fast; cracked injectors (the spanner) or plugs out, crank, clear; `drownedEngine` in the fault model, its class, the mechanic's lines, `?fault=drowned`
- [x] Tests (`tests/wading.test.ts`, the fault model's case); build; pictures of a ford dry and in spate
- [ ] The spanner's click on the injectors seen working in the browser (not done: scripted aiming failed; the intent is tested)
- [x] PROGRESS (change set 125), README, NOTES, CLAUDE.md
- [x] **Check-in:** the owner asked for W3 (21 Nov 2026)

## W3 checklist

- [x] Bridges at river crossings (`made.bridges`: share, span, limits by a fixed rule from where they are), the track level onto a deck, the channel left open under it; `Region.bridges`
- [x] The deck in the vehicle model (`sim/bridges.ts`: `deckTop` in `underWheel`, firm, no digging); the wheels' loads on it each tick, smoothed; strain over the limit, failure past it; `WorldState.bridges`; drawn (`view/bridgeView.ts`: deck, girders, rails, abutments, the limit's plates; fallen in the river)
- [x] An old ford beside every bridge (a way down to the river and up for what is too heavy; `Region.oldFords`, on the map and with depth posts)
- [x] Access ratings (`sim/access.ts`): the tracks, trails and old fords as a network; each stretch graded for a kind of vehicle at a mass in the weather (soft ground, climb, water against her wading depth, bridges); the last stretch straight in, winched, or cross-country; a route's rating is its worst stretch
- [x] Recovery plans: drive out (class 1-2), a crane brought (3), tow, carry, the low trailer; valid if one is no worse than very hard; **every truck in trouble on 50 estates in the wettest weather has one** (`tests/plans0..4.test.ts`)
- [x] Found by the check and fixed: side burns' level carried from far upstream (4 m above the ground at a confluence); a tank placed in a crater's tarn
- [x] The yard radio's and the board's job lines: how hard she is to reach (before a report: the class is the scouts' to find), or the easiest way home once reported
- [x] Tests (`bridges.test.ts`, the plan check); build; pictures
- [x] PROGRESS (change set 129), README, NOTES, CLAUDE.md
- [x] **Check-in:** the owner asked for W4 (21 Nov 2026)

## W4 checklist

- [x] Five new countries as data (`CONFIG.biomes`: `moor`, `valley`, `quarry`, `base`, `coast`) beside forest and snow: ground (peat, silt, rock, sand: `mud` laid over the wheels' ground), softness, plants, landforms, hazards, tracks' look, colours
- [x] Generator hooks, defaults as before: `landforms.kinds`, `hazards.order`, `camp` (the old camp: apron, huts, mast), `sea` (a shore along the east edge, the tracks as causeways, sand)
- [x] The sea in the water model (`waterAt`): wading, drowning, the hull's buoyancy
- [x] "By the estate number" (first page; `?biome=any`; the room code's first figure): the country in turn by the number, a second country's ground mixed in for some (`CONFIG.biomeMix`)
- [x] Tests: `tests/biomes.test.ts` (six countries on one number clearly different, measured; ten numbers by the estate number clearly different, five countries or more); the 50-estate plan check across every country; pictures of each
- [x] PROGRESS (change set 130), README, NOTES, CLAUDE.md
- [x] **Check-in:** the owner asked for W5 (21 Nov 2026)

## W5 checklist

- [x] Places worth finding, on their own random stream (`made.places`): the old depot (concrete yard, shed, hut), two viewpoints (cairns on the highest ground by a track or trail), the old road (from a track down to the river where no crossing is) behind a field gate, ending at an old bridge that has fallen in; on the map; `Region.pois`, `fieldGates`, `oldRoads`, a ruined bridge
- [x] Wrecks with a story: one left at the old depot (abandoned), one in the river under the old bridge (on her side, her engine drowned); dealt apart so the other trucks are as they were; names, pay for bringing them home
- [x] The field gate: shut, solid to a truck; opened and shut by hand (desktop click, VR trigger at its latch; intent `fieldGate`; `WorldState.gates`)
- [x] Finding a place pays once (`rewards.found`)
- [x] Tests (`tests/places.test.ts`; the jobs, severity, tank, bridge and estate tests told of the new jobs; the 50-estate plan check covers the story wrecks); build; pictures; the gate clicked open in the browser
- [x] PROGRESS (change set 132), README, NOTES, CLAUDE.md
- [x] **Check-in:** the owner asked for W6 (21 Nov 2026), and said not to change the roads for now (he will test before deciding)

## W6 checklist

- [x] Measured every country on the light tier from its busiest places (draws, triangles)
- [x] Bridges merged (about ten draws each to one per deck nearby, one for all their stone and posts); small things beyond `scenery.smallRange` not drawn (a tier setting); dead trucks' smoke and steam, and wound-home cables, not drawn
- [x] The frame-rate check (yard radio "Check the frame rate here", `?bench=1`): the estate's busiest places in turn, results on the readout and in the console; the readout names the country
- [x] The browser-or-engine assessment in NOTES.md
- [x] Tests (508), build; the check run in every country headless (draws and triangles only)
- [x] PROGRESS (change set 141), README, NOTES, CLAUDE.md
- [ ] **The owner's frame rates on the Quest, every country** (the definition of done's last line: only measurable on the headset)

---

# Run 2 (parts, diagnosis and repair): where it stopped

P1 to P6 built and checked in (change sets 107 to 113); the owner had not reported on P6 when run 3 began. **Not built:** P7 (the engine swap by the Drover's crane, in co-op) and P8 (every catalogue part's weight and size carried, the whole catalogue on the board, the timed diagnosis playtest). They stay on the list.

## Run 2 goal (for the record): parts, diagnosis and repair

---

## Run 4 goal: the heavy end

(Run 3, restoration, was begun in another session and is at its first check-in, S1: its plan follows this one. Run 2's P8 is still open.)

Add tracked armour and amphibious vehicles; tanks are the hardest recoveries: too heavy for anything but their own tracks and a tank transporter on a proper road.

**Done when** (the owner's definition):
- a tank can be found, diagnosed, started, driven to a road, loaded onto the transporter and brought home in co-op;
- an amphibious vehicle can cross a lake and a river and recover another vehicle from the far side;
- new wheeled vehicles are added as data with no new physics code;
- every wreck still has a valid recovery plan, and the Quest frame-rate target holds with a tank and a transporter on screen.

**How (RULES.md, FEEDBACK.md):** in testable pieces, a check-in after each.

| | Piece | What the owner can test at its check-in |
|---|---|---|
| **H1** | **Tracks, and the first tank.** `CONFIG.truck.track`; a tracked vehicle in the one vehicle model (road wheels on springs, the two tracks as two spinning things, steering by the tracks through the engine's row of the driveline, low ground pressure, scrubbing that tears the ground, marks the width of the plates). The **Torridon Thane**, a 55 t heavy tank, drawn, with her own controls, engine bay and parts; in the shop and on the proving ground. **Built (change set 116).** | Drive a tank: turn on the spot in neutral, tighter in low gears, across the mud, the marks she leaves. Open her engine deck and work the parts. |
| H2 | **Track faults and tank wrecks.** A thrown track, broken links, seized road wheels (the track as a part of each side; the fixes by hand with a bar and a spare link); the older cold-war tank (a petrol V12) and the tracked carrier as data; tank wrecks dealt on estates, class 4, far from the roads. | Find a tank with a thrown track and get her moving. |
| H3 | **The tank transporter and proper roads.** A heavy tractor and a low trailer joined at a fifth wheel (the first articulated vehicle: also run 2's low loader); firm wide roads on the estate from the gate to a few road-heads; loading a tank (she drives on, or is winched). The transporter off the road: very hard, with winches. | Bring a tank home on the transporter, alone and with a friend. |
| H4 | **Water.** Buoyancy and a hull's drag, a propeller, driving in and out of rivers and tarns; the 6x6 amphibious load carrier and the wartime amphibious truck; a leaking hull and a failed bilge pump. | Cross a tarn and a river; fetch a wreck from the far side. |
| H5 | **More wheels, and the plans.** A wheeled armoured scout car and one or two period trucks as data only; heavy wrecks in the jobs, the board's what-to-bring and the access checks; the frame-time check with a tank and the transporter on screen (the owner's, on the Quest). | The whole definition of done. |

### Notes on the brief
- "The access and recovery plan checks from run 2" do not exist under that name: run 2 built the four classes of job and the scout's report (P6). H5 builds the access rating on those.
- Open questions for the owner: a steering bar or two tillers; whether a tank's gun should do anything (it does nothing now); merging this branch into the one that publishes.

## H3 checklist

- [x] First part (change set as in PROGRESS.md): the Cromarty Sixty, a drawbar low trailer any truck tows; coupling, steering by the bar, brakes and winch from the towing truck; a tank winched aboard and carried
- [x] The heavy transporter tractor: the Strathmore Colossus (20 t ballast tractor, straight eight, six gears and low range)
- [ ] Firm wide roads on the estates, from the gate to a few road-heads; the trailer off the road: very hard, with winches
- [ ] A tank that drives herself up the ramps (now she is winched)
- [ ] **Check-in: the owner tests the first part**

## H2 checklist

- [x] The track as a catalogue part of each side (`trackL`, `trackR`); thrown, parted, seized road wheel in the model; a slack track comes off
- [x] The fixes: tensioner (spanner), walking it on, spare links (a new supply), penetrating oil; the mechanic's lines; `?fault=thrown|link|roadwheel`
- [x] Drawn: slack, thrown, parted; the seized wheel standing still
- [x] Tests (435); build; a picture. Change set 119. **Check-in: the owner tests the first half**
- [x] Second half, first part: a tank on every estate (`truck-tank`), far from the ways, with a starting fault and a track fault; map, jobs, pay
- [ ] Second half: the older cold-war tank and the tracked carrier as data (the carrier steering by its brakes); tank wrecks dealt on estates, far from the roads

## H1 checklist

- [x] `CONFIG.truck.track`, `noWinch`; the tracked branch of `sim/vehicle.ts` (mounts, bearing, the two tracks in the driveline, the steering gear, brakes, sideways grip, scrubbing, wide marks)
- [x] The Torridon Thane as data (`CONFIG.vehicles.thane`), her own sizes of engine, starter and gearbox in the catalogue
- [x] Her drawing (`view/truck/thane.ts`), her tracks and road wheels as two draw calls (`view/truck/tracks.ts`), her works, her parts register
- [x] Her controls: a steering bar, six gears, no range, 4WD, diff or winch levers; the status line
- [x] Shop, colours, kit, sound settings
- [x] Tests (`tests/tracks.test.ts`, 10; 419 in all); typecheck; build; headless Chromium on desktop
- [ ] Not checked: VR (the emulator was not run this piece), sound (not listened to), a real frame rate, buying her from the board by hand
- [ ] **Check-in: the owner tests H1**
## Run 3 goal: restoration (owner, 20 Nov 2026)

Parts and panels restored, not only replaced. Each part has a simple condition: **rust, damage (holes and dents) and mechanical wear**. Bodywork in the yard workshop (the barn): an angle grinder or wire brush takes rust back to bare metal, a welder and patch panels fill holes, a hammer and dolly take out dents, then primer and paint. Mechanical rebuilds: the parts washer, and small rebuild kits (starter brushes, a carburettor rebuild). **The work shows on the part**: ground areas bright bare metal, welded patches visible until painted, bare metal slowly rusting again if left. Restoring costs time and small consumables (discs, rods, paint), much less than a new part; a part rusted through too far cannot be saved. Light jobs (a wire brush, a quick patch) in the field; heavy work in the workshop. Restored condition feeds the decay look; several players can work on one vehicle at once. On the light tier the rust mask is coarser; the rules are the same.

**Done when** a rusty, dented, holed panel can be taken back to bare metal, patched, beaten straight, primed and painted, each step showing on it, and a worn starter rebuilt with a kit, in the barn and (the light jobs) in the field; restored parts make a truck look restored; co-op works; the light tier draws a coarser mask with the same rules.

**How:** in testable pieces with a check-in after each (FEEDBACK.md, 20 Nov).

| | Piece | What the owner can test |
|---|---|---|
| **S1** | **Condition, the wire brush, primer and paint.** Each part's condition (rust, holes, dents, wear) as numbers, dealt from a wreck's age as now; a WORK MASK on each part (cells of a few cm on it: bare, primed, painted, welded), kept in the simulation and drawn as a small 3D picture over the part (coarser on the light tier). The wire brush (field or barn) takes rust back to bright bare metal where it is held; bare metal rusts again slowly; primer and paint (the barn's spray gun) finish it. | Brush a rusty wing bright in the field; let it rust; prime and paint it in the barn. |
| S2 | **Holes and dents.** The angle grinder (barn: fast, wears discs), the welder and patch panels (barn: rods), a quick patch (field), the hammer and dolly; a part rusted through too far cannot be saved. Consumables on the shelves. | Patch and straighten a holed, dented panel; find one too far gone. |
| S3 | **Mechanical rebuilds.** The parts washer (barn); rebuild kits (starter brushes, a carburettor rebuild, a radiator re-core, ...) taking a worn part back. | Rebuild a worn starter and fit it. |
| S4 | **Restored trucks.** A truck's look and her far shape from her parts' conditions; several players on one truck; costs balanced against new parts; the light tier's mask checked for cost. | Restore a wreck with a friend. |

## S1 checklist

- [x] A part's surface in cells (`surfaceCells`), its condition (`conditionOf`: rust, holes; `PartLook.rust`, `holes`)
- [x] The wire brush (backpack, desktop 0): rust to bare, anywhere; bare rusts again (`rerust`)
- [x] Primer and paint cans (shelves, bench): bare to primed to painted, only in the workshop; painted all over, restored (holes kept)
- [x] Work kept by place on a truck (`TruckState.work`) and on a loose part (`LoosePart.work`), going with the part
- [x] Drawn: a 3D mask in the paint shader (bare bright and dulling, primer grey, paint fresh), coarser on the light tier
- [x] Tests (409); build; desktop in the browser (brush in the field; brush, prime, paint at the bench); VR brush with the trigger in the emulator
- [x] PROGRESS (change set 115), README, NOTES, CLAUDE.md
- [x] **Check-in: the owner asked for S2**

## S2 checklist

- [x] Holes as cells (`holeCells`), drawn open; the welder (workshop) patches them, the quick patch (anywhere) fills small ones; too far gone (`saveable`) nothing saves it
- [x] The angle grinder (workshop): a faster, wider brush; the hammer and dolly (workshop): dents beaten out where used, cracking paint
- [x] Consumables: discs and rods charged as used; the filler a can
- [x] Restored only with no hole open; holes 0, dents as beaten (`dentOf`)
- [x] Drawn: welded patches with their bead, filler, open holes; dents pressed less where beaten
- [x] Tests (413); build; desktop in the browser (weld, grind, hammer at the bench; pictures of holes, patches, primer)
- [x] PROGRESS (change set 117), README, NOTES, CLAUDE.md
- [x] **Check-in: the owner asked for S3**

## S3 checklist

- [x] Grime on a catalogue part (as worn as it is); the parts washer by the bench cleans one held in it; fouled plugs come clean
- [x] Rebuild kits on the shelves (starter, carburettor, distributor, radiator core, engine): on a clean part in the workshop, mend their faults, wear back to `rebuilt`; used up; a dead coil has none
- [x] A gummed carburettor (the Scout's, now a part that comes off): a fault, its mechanic's line, its fault-model case
- [x] Tests (430); build; desktop in the browser (washed and rebuilt a starter)
- [x] PROGRESS (change set 118), README, NOTES, CLAUDE.md
- [ ] **Check-in: the owner tests S3**

## S4 checklist

- [x] Her shell (the metal of hers that never comes off) worked as a part is; its look is hers; restored, she looks restored; parts not done keep their old look, parts done as she is fold back into her (`SHELL`, `foldLooks`)
- [x] Her far shape baked with one shape for each look among her parts (no longer refused)
- [x] Two at work on one truck: the work sent as changes (`net/workSync.ts`); wire brushes and hammers on the barn's shelves
- [x] Costs balanced: every panel at its worst under two thirds of new; a shell under half of a restored truck's difference (grinder 0.1, welder 0.15 a second)
- [x] The light tier's mask measured (an eighth of the high's); redrawn only where cells change; a shell's cells worked out before they are needed
- [x] Tests (453); build; desktop in the browser (her body brushed; restored; far); two browsers in a real room
- [x] PROGRESS (change set 121), README, NOTES, CLAUDE.md
- [ ] **Check-in: the owner tests S4** (restoration's last piece)

## P8 checklist (run 2's last piece; owner: "P8", 21 Nov 2026)

In three parts, a check-in after each:
- [x] **P8a, carrying:** a part takes the room its shape takes on a load floor, goes only where it fits (her lockers and her own load counted), slides forward; no room, it goes on the ground and the line says so; its weight where it lies (`sim/cargo.ts`). A part in hand clicks over her tailgate. A clock for the diagnosis playtest (the pay line says how long). Tests (458); build; desktop in the browser. PROGRESS (change set 122), README, NOTES, CLAUDE.md
- [ ] **Check-in: the owner tests P8a, and times a diagnosis**
- [x] **P8b, the gearbox** (owner: "just the gearbox"): the gearbox a part of every kind but the tank, behind her engine, on the crane by its own eye (by hand if light); with it out nothing drives; a stripped gearbox cured in the barn; the board sells gearboxes. Tests (474); build; desktop pictures. PROGRESS (change set 126), README, NOTES, CLAUDE.md. (The dynamo or alternator, batteries, fuel pump and filter, injection pump and axles still stay on: the owner asked for the gearbox only.)
- [ ] **Check-in: the owner tests P8b**
- [ ] **P8c, the Quest frame-time check:** draw calls and triangles from fixed views before run 2 and now, measured here; the owner's frame rate in the headset (the readout's last line).

## Run 2 goal: parts, diagnosis and repair

(The owner's brief calls it "run 1: parts, diagnosis and repair"; the quality tiers were the run before it, so it is counted as run 2 in NOTES.md.)

Make every vehicle a set of modular parts, and make diagnosing and fixing a wreck the heart of the game. Faults live on parts; players work out what is wrong by hands-on checks and clues, then fix it with parts they brought, or decide the wreck has to go home on the low loader.

**Done when** (the owner's definition):
- every existing vehicle is defined as slots and parts from one shared catalogue, small enough to read in one sitting;
- a starter motor taken from one truck can be fitted to another compatible truck, and it works;
- tests confirm every fault produces its symptoms and its fix clears it;
- seeded worlds produce wrecks in all four severity classes;
- an engine swap in the field with a wrecker's crane works in co-op;
- a player who doesn't know the faults can diagnose a quick-fix wreck in about 10 to 15 minutes (the owner's playtest);
- frame time on the Quest is no worse than before the run (the owner's measurement).

**How (FEEDBACK.md, 20 Nov):** in testable pieces, with a check-in after each. Nothing is done in one go.

## The pieces

| | Piece | What the owner can test at its check-in |
|---|---|---|
| **P1** | **The catalogue and the starter motor.** `CONFIG.catalogue` (the shared parts, with light/heavy and petrol/diesel variants as tags) and every kind's `slots`; `TruckState.fit` (what part is in each slot, its wear and its faults). The starter motor becomes the first mechanical part that comes off (spanner, bonnet open) and goes on any truck whose slot's tags it matches. Two new faults on it: **seized** (the solenoid clunks, the voltmeter sags hard, nothing turns; she can still be bump-started) and **weak** (worn brushes: a slow groan on good batteries, too slow to fire). The board sells the starters. | A wreck with a dead starter: work out it is the starter (not the batteries), take a good one off another truck (or buy one), fit it, start her. `?fault=starter` and `?fault=weakstarter`. |
| P2 | **The existing faults moved onto parts.** Batteries (charge, health) onto the battery; air in the line and the bleed screw onto the fuel filter and lift pump; the stop lever onto the injection pump; coolant onto the radiator (and a **leaking radiator**: drips under her, the level falls). **Water in the fuel filter** (new: she runs rough and dies; drain the bowl). The multimeter, dipstick and filler checks read the parts. | The four old fixes play as before; a radiator that leaks; water in the filter. |
| P3 | **Starting spray** (owner, 20 Nov: ether into the air intake, "a key part of starting old vehicles"; called starting spray, on a can of the game's own: "Easy Start" is a real product's name). **Engine faults and the compression gauge.** Low compression (fast, uneven cranking, hard starting, blue smoke, weak) and a seized engine (nothing turns, not even bump-starting: cannot be fixed in the field). The compression gauge in the backpack, screwed into an injector or plug hole while someone cranks. Listening and watching while another player cranks (already true in co-op: their sound and smoke are yours). | Tell a seized starter from a seized engine; read compression. |
| P4 | **A petrol engine.** One kind goes petrol (proposed: the Lochaber Scout, as utility 4x4s of her era mostly were): carburettor and petrol fuel pump in place of injection, plugs, distributor (cap and points), coil. **No spark** faults on each; the spark tester; a petrol engine stops by its ignition, not a stop lever. | A Scout that cranks well and won't fire: find which of plugs, points, cap or coil. |
| P5 | **Running gear.** A jammed gear selector, brakes stuck on (moved onto the axles' parts), flat, perished and missing tyres, a broken wheel; **the jack and the spare wheel** (wheels come off); the tyre gauge. | Change a wheel in the field; free a jammed selector. |
| P6 | **Severity classes and the scout's job.** Every wreck's faults put her in one of four classes (quick fixes; carried parts; a major part lifted in by crane; low loader or tow). Seeded estates deal wrecks in all four. A player who goes out in a Scout can tell the class by checks, and the board says what that class needs to bring. | Find the class of each wreck on a few seeds. |
| P7 | **The engine swap by crane, in co-op.** The engine as a part far too heavy for hands: the Drover's crane hook on its lifting eyes, out of one truck and into another; two players (one at the crane box, one guiding). | Swap an engine with a friend. |
| P8 | **Carrying, weight and the shop.** Every catalogue part's weight and size on the truck that carries it (a spare wheel and a whole engine are big); the board sells the whole catalogue. The owner's playtest of diagnosis time; the Quest frame-time check. | Kit out a trip; the timed diagnosis. |

The order may change as the owner tests. Each piece updates PROGRESS.md, README.md, NOTES.md and this file.

## P1 checklist

- [x] `CONFIG.catalogue` and each kind's `slots`; `sim/catalogue.ts` (what fits what)
- [x] `TruckState.fit` (only what differs from her own); `LoosePart.fit` for a catalogue part off a truck
- [x] The starter in each kind's parts register (bolts on her drawn starter, under the bonnet) and named in her drawing
- [x] The starter's model: none fitted, seized, weak, unbolted; through her own ring gear (her kind's starter numbers)
- [x] Off one truck, onto another whose slot it fits (tags), and it works; not onto one it does not fit
- [x] Faults `starter` and `weakStarter` (`?fault=starter|weakstarter`), in the shop wrecks' pool and the start's random pool; the mechanic's lines
- [x] The board sells the catalogue's parts (starters, and the radiators, which became catalogue parts by their name)
- [x] Tests (17 new, 335 in all); typecheck, test, build; headless Chromium: the desktop unbolt / take off / refit on a Ranger and a Scout, the board
- [x] PROGRESS (change set 107), README, NOTES, CLAUDE.md
- [x] **Check-in: the owner tested P1** ("barn works, starter swap works"); the missing barn on one estate in ten fixed (change set 108)

## P2 checklist

- [x] `sim/faults.ts`: every fault as data (system, part, deal, present); conditions deal lists of them; the old four unchanged
- [x] A leaking radiator (its fault travels with it): drips, a wet patch, faster hot
- [x] Water in the fuel filter: the glass bowl, the drain tap (a new control), then bleeding
- [x] The mechanic's lines; `?fault=leak|water`; in the pools
- [x] `tests/faultModel.test.ts`: every fault's symptoms and fix (346 tests); build; pictures of the bowl and the tap
- [x] PROGRESS (change set 109), README, NOTES, CLAUDE.md
- [x] **Check-in: the owner asked for P3** (and, before it, for starting spray)

## P3 checklist

- [x] Low compression and a seized engine, on the engine part (`compression`, `seized`); `?fault=worn|seized`
- [x] Starting spray: the can (shelves, every kit), the intake on every kind, ether in the model (fires without diesel; catches lower; knocks and wear when overdone)
- [x] The compression gauge: the backpack's sixth tool (7), screwed in at an injector, holds its peak, the dial
- [x] The mechanic's lines; tests (360); build; desktop checked in the browser
- [x] PROGRESS (change set 110), README, NOTES, CLAUDE.md
- [x] **Check-in: the owner asked for P4**

## P4 checklist

- [x] The Scout petrol: her slots, the spark (sim/ignition.ts), her ignition stops her, her choke, a self-filling carburettor
- [x] Dead coil, dirty points, cracked cap, fouled plugs; a stand-in for faults a kind cannot have (`INSTEAD`)
- [x] The spark tester (8); cleaning the points with the screwdriver; plugs, distributor and coil come off
- [x] Her engine drawn petrol; the choke labelled; her sound the recordings
- [x] Tests (375); build; desktop checked in the browser
- [x] PROGRESS (change set 111), README, NOTES, CLAUDE.md
- [x] **Check-in: the owner asked for P5**
## P5 checklist

- [x] Wheels as parts: a place per wheel on every kind (nuts with the spanner), catalogue slots `wheel:heavy` / `wheel:light`; a wheel off her leaves her corner on its brake drum
- [x] The jack: set under an axle end, pumped up and let down (hold), a support force in her model; a wheel comes off only when it carries nothing
- [x] Faults: jammed selector (penetrating oil), brakes rusted on (on the axle), flat, perished and missing tyres, broken wheel; the mechanic's lines; `?fault=selector|brakes|tyre|perished|notyre|broken`
- [x] The tyre gauge (9)
- [x] Tests (389); build; desktop wheel change in the browser; the jack in the WebXR emulator
- [x] PROGRESS (change set 112), README, NOTES, CLAUDE.md
- [x] **Check-in: the owner asked for P6**

## P6 checklist

- [x] Each fault's class (`needs`); `severityOf` from the faults she has now and missing slot parts
- [x] A class-4 fault: the stripped gearbox (`?fault=stripped`), its mechanic's line, its fault-model case
- [x] An estate's three trucks in trouble dealt three different classes from its seed; `found`
- [x] The scout's report: the yard radio's *Report on a job…*, the board's *The jobs…* with what to bring; locked once she is moved; the scouting fee
- [x] The yard radio opening again (broken since change set 101)
- [x] Tests (398); build; desktop radio and board in the browser; the wrist card in the WebXR emulator
- [x] PROGRESS (change set 113), README, NOTES, CLAUDE.md
- [x] **Check-in: the owner asked for P7**

## P7 checklist

- [x] The engine a place of every kind's register: mounting bolts, a lifting eye, drawn as `engine`; far too heavy for hands
- [x] No engine in her: nothing turns, the gearbox joined to nothing; the fan gone with it
- [x] The crane's hook on the eye: lifts her while bolted; out when unbolted; a hung load a pendulum on the cable, its weight on the jib's head
- [x] Let down: rests on the ground or a load floor; the hook off it then; seats in an empty bay it fits, guided eye to eye
- [x] Guiding by hand (desktop hold and move; VR grip); intent `guide`
- [x] An engine ordered arrives outside the barn for the crane; the mechanic's lines; an engine out is a crane job (class 3)
- [x] Tests (404): the whole swap with two players; build; desktop in the browser (bolt, hook on the eye, out, guided, down, hook off); VR grip in the emulator
- [x] PROGRESS (change set 114), README, NOTES, CLAUDE.md
- [ ] **Check-in: the owner tests P7**

- Not in P2 after all: the batteries and the fuel filter as parts that come off (their faults are listed against them, but they stay on); the fuel filter could come off for a swap in P8 or when asked.

## P3 design: starting spray (owner's ask, 20 Nov 2026)

- **The can:** a supply, on the barn's shelves and in each truck's kit; held at the air intake (the air cleaner's mouth on a diesel; the carburettor's throat on a petrol engine, P4) with the trigger or the click held, it squirts.
- **The model:** ether in the intake (`systems.ether`, used up as she turns, gone in a few seconds). Ether lights at a far lower temperature than diesel, so while it is there cylinders fire even when she turns too slowly for diesel to light (a weak starter, tired batteries, cold, low compression). Each fires on the ether alone, whether or not fuel arrives.
- **So it is a test as well as a help:** she barks a few times on the spray and dies → she turns and has compression, and the fuel is not reaching her (air in the line, the stop lever, water in the filter). She will not fire even on the spray → the trouble is turning or compression. Nothing turns → the spray cannot help (a seized starter or engine).
- **Too much:** a long squirt and she knocks hard (the sound from the model: early, violent firing), and every hard knock wears her compression (the engine part's fault, P3). The old mechanics' warning, as a consequence, not a rule.
- The mechanic suggests it where it would help, and warns after too much.

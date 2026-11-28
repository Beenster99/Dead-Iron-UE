# Find, Fix, Drive: specification for the first playable slice

The owner's specification, as given (November 2026). "Find, Fix, Drive" was the working title; the repository and game are named Dead Iron.

## Purpose and scope

Build a browser VR game where the player finds a dead truck, works out why it will not start, fixes it by hand, starts it, and drives it through mud. This spec covers the first playable slice only: one truck, one yard, one muddy track.

The slice has to answer one question: is diagnosing and then driving the same machine fun in VR? Everything that does not help answer that is out of scope for now.

The game is inspired by YouTube channels that rescue old heavy machinery. It must not use any real channel's name, branding or likeness, and the truck is a generic design with no real manufacturer's badges.

## Inspiration and feel

The core loop is find, fix, first start, drive. The first start is the emotional peak, so it gets the most polish: slow cranking, a cough, a cloud of smoke, then the engine settling into a rumble.

- Fixing should feel like real fault-finding. The player gathers evidence with eyes, ears and hands, then decides what is wrong. There is no "click the red part" repair.
- Driving should feel like MudRunner in VR: slow, heavy and deliberate. Getting stuck and winching out is part of the fun, not a failure state.
- The two halves connect. The quality of the repair shows up in the drive. A skipped step comes back as a problem on the track.
- Tone is calm and hands-on, with no timers, scores or fail screens in the first slice.

## Platform and technical constraints

The game runs in the Quest browser as a WebXR page with no install, and also runs on desktop with mouse and keyboard for multiplayer fun.

- Own repo, own app. Keep it separate from Workboat World, like the timber game, so it can be linked by URL handoff later.
- Same stack as Workboat World. Before writing code, read the Workboat World and timber game repos and match their engine, build setup, folder layout and VR input conventions. Reuse code by copying it in, not by depending on those repos.
- Performance target: a steady 72 fps on a standalone Quest 3 in the browser. Budget for one detailed truck, some low detailed trucks to interact with, and a low-poly world.
- No general physics engine for the truck. Use the custom vehicle model described below. A physics library is acceptable for loose props only if the existing games already use one.
- Comfort: seated play while driving, standing or seated while fixing. Smooth locomotion with snap turn on foot, plus teleport as an option.
- Desktop mode must allow every interaction needed to complete the slice, so the game can be tested without a headset.

## Art style and scenery

The world uses the same art style as Workboat World and is generated with the same real-terrain scenery pipeline. Check the timber game first, because it already runs a land vehicle on that pipeline.

- Location: one small real area of hill farm or forestry ground, roughly 500 m across, with a track running through it. Pick somewhere with a gentle slope and a low, wet section. (Chosen since: Machrie Moor, Arran. See `LOCATION.md`.)
- The yard: a farmyard with an open-fronted shed where the truck sits, a workbench, and a gate onto the track.
- The track: about 600 to 800 m from the yard gate to a second gate, with firm ground, one long soft section and one deep bog.
- Softness map: the pipeline output needs one extra layer, a per-point ground softness value from 0 (hard) to 1 (bog). Paint it by hand for this slice, then derive it from terrain data later.
- Dressing: weeds, rust, tarpaulin, puddles and scrap around the truck, so that it reads as abandoned for years.

## The truck

The test vehicle is a generic ex-army 4x4 cargo truck from around the 1960s to 1970s: about 7 tonnes, a bonneted cab, a flatbed, and a slow six-cylinder diesel of about 6 litres.

The bonneted layout is chosen so the engine sits at chest height behind lift-up side panels. That keeps under-bonnet work comfortable in VR.

### Under the bonnet (all interactive)

- Two 12 V batteries in a side locker, wired as a 24 V system, with a master switch
- Fuel tank with filler cap, fuel filter with a bleed screw, and a hand priming lever on the lift pump
- Injection pump with an external stop lever, linked by cable to a pull knob in the cab
- Oil dipstick and oil filler
- Radiator cap and visible coolant hoses
- Exhaust stack, visible from the cab, for smoke

### In the cab (all grabbable)

- Steering wheel, gripped with one or both hands
- Gear lever, 4 forward and 1 reverse, with an automatic clutch for the first slice
- High and low range lever, four-wheel-drive lever, rear diff lock lever, handbrake
- Master switch, starter button, hand throttle and engine stop pull
- Winch control lever
- Gauges: oil pressure, coolant temperature, voltmeter, fuel level

Throttle and brake are on the controller triggers. Build the truck from modules (chassis, axles, cab, engine, bed) in the same spirit as the modular boats, so later vehicles can share parts.

## Engine and fault model

The engine is a small simulation, not a script. Faults are set as starting states, and every symptom the player sees or hears is computed from those states.

### State the model tracks

- Electrical: battery charge, master switch, starter engaged
- Fuel: tank level, how well the line is primed (0 to 1), stop lever position and whether it is seized
- Mechanical: engine speed, oil level, oil pressure
- Cooling: coolant level, coolant temperature
- Load: torque demanded by the drivetrain

### Rules

- Cranking speed depends on battery charge. Below a threshold the starter only clicks.
- The engine fires only if it is cranking fast enough, fuel is reaching the injection pump, and the stop lever is in the run position.
- Exhaust smoke follows fuel delivery: none when no fuel is injected, white while cranking with fuel, black under heavy load.
- Coolant temperature rises with load and rises much faster when coolant is low.

### Faults in the first slice

Each new game picks one at random and does not tell the player which.

| Fault | What the player notices | Check that confirms it | Fix |
|---|---|---|---|
| Flat batteries | Dim voltmeter, a click or a slow groan, no proper cranking | Multimeter across the batteries reads well under 24 V | Connect the booster pack with jump leads, or fit the charged pair from the workbench |
| Air in the fuel system | Cranks strongly, no smoke, never fires | Tank is empty; opening the bleed screw and pumping gives air or nothing | Fill from a jerry can, open the bleed screw, pump the primer until solid fuel flows, close the screw |
| Seized stop lever | Cranks strongly, no smoke, never fires | Bleed screw gives solid fuel; stop lever on the pump is stuck at stop and the cab knob will not move it | Apply penetrating oil and work the lever by hand until it moves freely |

The second and third faults look the same from the cab. Only the bleed screw check separates them, and that is the diagnosis puzzle.

### Bodges carry into the drive

- Jump-started without swapping batteries: the truck will not restart if it stalls on the track.
- Bled in a hurry, with the primer stopped before solid fuel: the engine hunts and may die under load in the bog.
- Coolant is always low at the start. If the player never checks and tops it up, the engine overheats on the climb.

## Diagnosis and repair in VR

Every check and fix is done with the hands on a real part of the truck. There are no menus, part lists or highlight-to-repair prompts.

### Tools

Tools come from a backpack, the same pattern planned for Workboat World, with no tool belt. The workbench in the shed holds the larger items.

- Backpack: multimeter, spanner, torch, can of penetrating oil
- Workbench: booster pack with jump leads, a charged pair of batteries, a jerry can of diesel, a can of water, a can of engine oil

### Interaction rules

- Parts are oversized and forgiving to grab. Caps, levers, clamps and leads snap into place when brought close.
- A tool does its job when held on the right part. The spanner on the bleed screw opens it with a wrist turn; the multimeter probes snap to battery terminals.
- Liquids are visible: fuel dribbling or spitting air at the bleed screw, coolant level through the open radiator neck, oil on the dipstick.
- Nothing is labelled as faulty. The multimeter display, the gauges, the smoke and the sound are the only readouts.
- The player can try to start the truck at any time. A failed start is information, not a penalty.

### Desktop equivalents

On desktop, click and drag stand in for grabbing, and number keys select tools, following the toolbar pattern planned for Workboat World.

## Driving model and mud

The truck uses a custom raycast vehicle model: one ray per wheel, a single rigid chassis, and a drivetrain fed by the engine model above. Start from the tractor code in the timber game if it fits.

### Chassis and suspension

- Each wheel casts a ray down to the terrain and applies a spring and damper force to the chassis.
- Suspension is soft and long-travel, so the cab rocks on braking and wallows over ruts.
- Run the vehicle simulation at a fixed timestep, independent of frame rate.

### Drivetrain

- Engine torque comes from a simple torque curve with heavy flywheel inertia, so revs rise and fall slowly.
- Torque passes through the gearbox, the high or low range, and then to the rear axle, or to both axles when four-wheel drive is engaged.
- Axles have open differentials: a spinning wheel takes the torque. The rear diff lock forces both rear wheels to turn together.
- Too much load at low revs stalls the engine.

### Mud

- Each wheel reads the softness value under it. Softer ground means more sinkage, more rolling resistance and less grip.
- Sinkage grows while a wheel spins in place and recovers slowly when it rolls on.
- Ruts are painted into a small texture that follows the truck and darkens and lowers the ground visually. Do not deform the terrain mesh.
- Wheels throw simple mud particles in proportion to slip.

### Winch

- The front winch has a hook the player carries by hand to one of several fixed anchor points (trees, a post).
- The cab lever winds in. The cable applies a pulling force to the chassis, with a load limit.
- The bog on the track is tuned so that it cannot be crossed without low range, diff lock and, most times, the winch.

### Comfort

Top speed is about 40 km/h on firm ground and walking pace in mud. The cab frame stays in view at all times. Add an optional vignette on turns.

## Audio and feedback

Sound carries most of the feeling of weight, so the engine audio is driven directly by the engine model, never by canned sequences.

- Starter: cranking pitch and rhythm follow cranking speed, from a single click, through a slow groan, to a healthy churn.
- First start: individual cylinders catch unevenly, revs stumble up, then settle to a lumpy idle over a few seconds, with a burst of white smoke from the stack.
- Running: layered loops crossfaded by engine speed and load. The note deepens and slows audibly when the truck digs into mud.
- Faults: hunting revs when the fuel is poorly bled; a rising fan roar and ticking when hot.
- Truck noises: gear whine, cab rattles at idle, suspension creaks, mud slap, winch motor and cable strain.
- Cab shake: a small idle vibration on the cab and mirrors, stronger at low revs under load. Keep it off the player's camera.
- Haptics: controller rumble on the wheel and levers, scaled with engine load and wheel slip.

Generated or placeholder sounds are fine for the first slice, as long as they respond to the model.

## First slice walkthrough and acceptance criteria

A full run of the slice should take a first-time player about 15 to 25 minutes.

### Walkthrough

1. The player starts in the yard, facing the shed, and finds the truck under a tarpaulin.
2. They try the starter and get the symptom for the hidden fault.
3. They check the batteries, the fuel and the stop lever until they find the cause.
4. They fix it, and ideally also check the oil and top up the coolant.
5. They start the engine: cranking, smoke, rumble.
6. They drive out of the yard gate and along the track.
7. They get through the soft section using low range and four-wheel drive.
8. They bog down, lock the diff, run out the winch and pull through.
9. They reach the far gate, stop, and pull the engine stop. The slice ends there, with an option to start again with a new random fault.

### Done means

- [ ] Runs in the Quest 3 browser at a steady 72 fps, and on desktop without a headset
- [ ] All three faults can be diagnosed and fixed using only the truck, the tools and the senses
- [ ] The two cranks-but-will-not-fire faults can be told apart only by the bleed screw check
- [ ] Starter and engine sound change continuously with battery charge, engine speed and load
- [ ] Each of the three bodges produces its consequence during the drive
- [ ] The truck can stall, sink, spin a wheel on an open diff, and recover with diff lock and winch
- [ ] The bog cannot normally be crossed in high range and two-wheel drive
- [ ] A full run causes no motion discomfort for a regular VR user
- [ ] No real brand names, badges or channel references appear anywhere

## Build order, out of scope and open questions

Build the driving first, because it carries the most technical risk on a Quest browser.

### Build order

1. Repo set up to match Workboat World, with a flat test ground and a grey-box truck that drives in VR and on desktop.
2. Raycast suspension, drivetrain, gears, range, four-wheel drive and diff lock. Tune for weight.
3. Softness map, sinkage, slip and ruts. Then the winch.
4. Engine model wired to the drivetrain, with model-driven sound.
5. Real terrain, yard and track from the scenery pipeline.
6. Under-bonnet parts, tools and the three faults.
7. Bodge consequences, first-start polish, truck art pass.
8. Performance pass on the headset.

Stop after step 3 and after step 6 for a playtest before going further.

### Out of scope for the first slice

- Finding and buying vehicles, money, auctions and progression
- More than one vehicle, tracked vehicles and trailers
- Multiplayer
- A manual clutch
- Real terrain mesh deformation
- Bodywork, welding, painting and cosmetic restoration
- Any link to or from Workboat World

### Open questions

- [x] Which real location should the yard and track be generated from? Machrie Moor, Arran (`LOCATION.md`).
- [ ] Should the game have its own name before the repo is created? (The repository was created as Dead Iron; the game uses that name.)
- [ ] Is an automatic clutch acceptable for the slice, or is a manual clutch part of the feel?
- [x] Should the truck model be built with the same one-off model workflow used for the Workboat World ships? (Done that way, 10 Nov 2026: built in code in modules, with Workboat World's pixel paint. `PROGRESS.md`, change set 2.)

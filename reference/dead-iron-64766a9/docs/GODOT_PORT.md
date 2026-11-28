# Dead Iron on Godot: an approach, and a prompt to start it

The owner, 11 November 2026: "I'd like to redevelop this POC into a full game on Godot engine, for PC VR specs. Can you create a detailed prompt to port this, or suggest an approach (I'd like to keep developing this for standalone VR too)."

This is advice and a starting prompt, written from inside the browser game's code. Nothing here has been tried in Godot. Where something needs checking against the Godot version you pick, it says so.

## What the full game is (owner, 11 November 2026)

Two ideas blended, in the owner's words:

1. **The joy of getting an old wreck to run.** "The joy is in finding an old wreck and just running it, getting it to run, because the engines are so old and robust, they just need a few things to fix them, like we've got in the game. That's got to be a key joy moment." (After the YouTube channel the owner names as his inspiration; in the game it is named only in an "inspired by" credit, whose wording he is to give.)
2. **Expeditions, and helping each other.** Exploring, and cooperative recovery: "there's many games with winches, but having the winch in a block, having planks and inflation cushions and things like this is a unique combination."

So the game is about: driving old trucks with good physics off road; **preparing** (loading the truck with what the expedition will need is part of the play; a tent, to sleep the night and skip to day); **the expedition** itself (exploring, adventure); and **getting your friends out of a fix** with the kit.

**Vehicles:** old trucks and old utility 4x4s as the theme. British first (the heavy recovery and haulage lorries and the utility 4x4s of the 1950s to 1970s), then other countries' as packs: German, French, American.

**Scenery:** "I'd probably revert back to the real world sceneries, but with some custom elements in it to make the adventuring work interesting." The reference already has the tools for a real place (`tools/terrain/build.py`, Saddell from Scotland's LiDAR and OpenStreetMap) and for made elements (the generator's tracks, hazards, trails, jobs, buildings). The full game lays the second over the first: real ground, with tracks, wrecks, hazards and trails placed by the generator's rules or by hand.

**A flag on real makers' names.** The owner named real makers as the starting point. The reference's rule is original designs under invented names, with no real badge or model, and that should stay the rule for a game that will be sold unless the makers' names and shapes are licensed: names and badges are trade marks, and distinctive vehicle shapes can be protected too. "In the character of" a kind of lorry, as the reference's vehicles are, is the safe course; a licence is the other. This is a question for someone who advises on trade marks before any real name goes on a store page.

## Lessons from three games (carry these, not just the code)

The owner: "all the learnings we've got from developing VR and desktop cross-play games ... grab to move, and then it translates into grabby elastic hands for the desktop user ... lots of learnings from the boat game that really work." They are recorded in the three repositories' `PROGRESS.md` files (Workboat World `SWVR`, Big Timber `BigTImberVR`, Dead Iron); the ones to build in from the first day:

- **Grab-to-move is the VR player's main way of placing themselves**: squeeze a free hand's grip and pull, in all three directions, two hands to turn. It is never blocked by collision, on foot or in the seat. Climbing hand over hand onto things comes from the same move.
- **Sticky hands**: a hand that has taken a control stays on it until let go, so nothing is dropped by a wobble.
- **The desktop player gets the same reach by other means**: a reticle with "elastic" hands that reach to what is looked at, a click that puts a sticky hand on a control and the walk keys then work it, climbing onto a wing with a key, crouching. Every feature is built for both on the day it is made; VR and desktop players play together as equals.
- **A free VR hand can press a switch along a short pointer beam**, under rules that keep the triggers safe as pedals.
- **Controller on desktop**: only what is needed while driving is on the buttons (steering, pedals, gears, shifters, handbrake); once-only switches are looked at and pressed. Y cycles the outside views (in the seat, round her, a fly-past).
- **How a hand sits on the controller** was fitted on the headset by the owner (`CONFIG.avatar.handTurn`): take the numbers, do not reason them out again.
- **Riding comfort**: in the seat the eyes are fixed in the cab with the body and neck steadying the head by a few bounded degrees and centimetres.
- **On the Quest**: never draw the scene twice in a frame expecting the first drawing's depths; watch draw calls before triangles; far things as one baked shape; things nobody is near go to sleep.
- **What the game says in words is almost nothing**: nothing names a fault. The gauges, the smoke and the sound are the readouts; the one cheat is the old mechanic's opinion when asked.
- **The owner cannot hear or see what a session builds**: measure sound, take pictures, and say plainly what was not checked.
- **Figures**: desktop players have legs; a VR player's are not tracked and are left off.

## The short answer

1. **Don't translate the browser game file by file. Rebuild it in Godot with the browser game as the specification.** About half of this repository is worth carrying over almost unchanged in meaning (the truck's model, the faults, the estate generator, every number in `src/config.ts`, the tests); the other half exists only because it is a web page (Three.js drawing, shader patches, WebXR, PeerJS, building every shape in code) and should be done the Godot way from scratch.
2. **One Godot project, two quality tiers.** PC VR (Forward+ renderer, shadows, real deformable ground, modelled vehicles) and standalone Quest (Mobile renderer, the budgets this game already lives within) from the same project and the same simulation. That is how you "keep developing for standalone too" without maintaining two games.
3. **Keep the browser game alive as the reference, not as a second product.** It stays playable at its address, and its tests become the Godot port's acceptance tests (see "Golden traces"). New features go into Godot once the port has caught up; until then the browser game is where ideas are cheap to try.
4. **Prove the hard part first.** The first milestone is not a pretty yard; it is the Ranger driving through mud on a flat field in a headset, matching the browser game's numbers.

## What carries over, and what doesn't

| Carries over (the game's substance) | How |
|---|---|
| The vehicle model: one rigid chassis, a ray and spring per wheel, tyre forces, mud (softness, sinkage, drag), ground pressure (`src/sim/vehicle.ts`) | Translate the maths. **Keep it a custom ray-cast vehicle on a fixed 60 Hz tick with 4 sub-steps**; do not use Godot's `VehicleBody3D`, whose tyre and driveline model is not this one |
| Driveline solved as one set of equations (`driveline.ts`), the diesel (`engine.ts`), what she runs on and the smoke (`systems.ts`), faults as starting states, repairs as intents | Translate |
| The dig map, winch and cable, snatch block, kinetic rope, planks, shovel, crane, transporter deck (`dig.ts`, `winch.ts`, `kit.ts`, `rope.ts`, `deck.ts`) | Translate |
| The estate generator (`world/generate.ts`): burns, ground, landforms, tracks by way-finding, hazards, buildings, recovery jobs, side trails, all from a seed | Translate, with its own random number generator copied exactly, so **the same seed makes the same estate in both games** |
| Every tunable number and its comment (`src/config.ts`), every vehicle's layout (`CONFIG.vehicles`, `view/truck/works.ts`) | Export to data files (JSON or Godot resources) by a script, not by hand |
| The rules: hands on parts, nothing labelled faulty, model not script, outcomes from the model | Unchanged. They are in `CLAUDE.md` and should open the new project's `CLAUDE.md` |
| The docs: `SPEC.md`, `RECOVERY_KIT.md`, `WRECKS_AND_VEHICLES_PLAN.md`, `PROCEDURAL_MAPS_STUDY.md`, `PROGRESS.md`'s decisions | Copy across as the design record |

| Does not carry over | Do instead |
|---|---|
| Shapes built in code (`view/truck/*.ts`, `sceneryView.ts`) | For a full game: vehicles modelled in Blender, exported as glTF, with named empties where `works.ts` now has coordinates (controls, dials, filler, dipstick, tow points). The code-built ones can be exported once from the browser (three.js has a glTF exporter) as placeholders, so the port is drivable before any art is made |
| Three.js materials patched by text (`terrainView.ts`, `celStyle.ts`, `pixelPaint.ts`) | Godot shaders. The cel look is a few lines in a Godot spatial shader (a light function with bands) plus an outline pass; the ground's detail, wheel marks and ruts become a terrain shader reading the same maps |
| WebXR, the emulator tricks, the Quest browser's quirks | Godot's OpenXR, with the Meta vendor plugin for standalone |
| PeerJS multiplayer | Godot's high-level multiplayer (ENet, or Steam's networking for a Steam release). Keep the design: the host steps the world, players send intents and their pose, the host sends snapshots |
| Sound through the Web Audio API | Godot audio buses; the engine loops as they are; the computed layers (the beat, squeal, wash) through `AudioStreamGenerator` or baked loops whose pitch and level the model sets |
| The first page, save keys in the browser's storage | A Godot menu scene and `user://` saves |

## Language: the one real decision

The simulation is about 6,000 lines of arithmetic that must run 240 small steps a second per awake truck.

- **C# (recommended for the simulation).** TypeScript to C# is close to mechanical, it is fast, and the tests port to a normal C# test runner that runs without Godot at all, as vitest does now. **Check before committing:** C# projects exporting to Android (the Quest) arrived in Godot 4.2 as experimental; confirm it is solid in the Godot version you choose, on a Quest, in the first week. If it is not, the fallback is below.
- **GDScript (for scenes, hands, UI, glue).** Simple and native; too slow for the truck's inner loop if every wheel of several trucks is in it.
- **Fallback if C# on Quest disappoints:** the simulation as a GDExtension in C++ or Rust. More work, runs everywhere.

Keep the split this game already has: **simulation separate from drawing**. The world is plain data stepped by one function; views only read it. In Godot that means the simulation is a plain C# library with no `Node` in it, and scenes read its state each frame. This is what makes multiplayer, tests and the two quality tiers cheap.

## Golden traces: how to know the port is right

The browser game's tests drive the real model in Node. Use that:

1. A small script in this repository runs set pieces (start from cold with each fault; drive lane A's mud; winch out of a bog; the kinetic rope; a full estate drive) and writes **the inputs each tick and the state every so often** to JSON.
2. The Godot simulation replays the same inputs and must match within a tolerance (positions to centimetres, revs to a few rpm).
3. The estate generator is checked the same way: seed in, heights and tracks out, compared.

Floating point will differ slightly between JavaScript and C#, so compare within tolerances over short runs, not bit for bit over long ones. With this in place, a port session can be told "make trace 7 pass" and you can trust the result without driving it yourself.

## What PC VR lets you add (and standalone keeps as now)

| | Standalone (Quest) tier | PC VR tier |
|---|---|---|
| Ground | 2.5 m grid with levels of detail, rut patch round you, as now | A finer grid near you, ruts and berms as real geometry over a wider area, tessellation or a clipmap |
| Light | One sun, no shadows, as now | Shadows from the sun, headlamp cones that light the ground, wet ground that shines |
| Vehicles | About 20,000 to 30,000 triangles each, far ones baked | Full interiors, moving suspension parts, more of the engine to work on |
| World | 3 km estate | Bigger estates or several joined; more scenery; weather |
| Water | Drawn ribbon, splash particles | Water with depth that drags the wheels and floods an engine with a low intake |

Build the standalone tier first inside Godot (it is what exists), then raise the PC tier with switches, so neither is an afterthought.

## Stages

| Stage | What | Done when |
|---|---|---|
| G0 | Project set up: Godot 4 (latest stable), OpenXR, a flat field, a grey box you can stand in on PC VR and on a Quest build. C# on Quest confirmed or the fallback chosen | Both headsets show the field at their refresh rate |
| G1 | The simulation library: vehicle, driveline, engine, systems; config exported from `config.ts`; golden traces for driving and starting | Traces pass; the box drives on the flat field with desktop keys |
| G2 | Mud and the dig map, winch; the proving ground's lanes | Mud and winch traces pass; ruts drawn |
| G3 | Hands: the control classes (wheel, gear stick, levers, switches, hinged panels), sticky hands, grab-to-move, the seat, desktop reticle | The Ranger (placeholder model exported from the browser game) is started and driven by hand in VR and on desktop |
| G4 | Finding and fixing: under-bonnet parts, tools, the faults and bodges, the mechanic's hint | Each fault found and fixed by hand; fault traces pass |
| G5 | Terrain from a real place with the generator's elements laid over it (made estates kept as a second kind); map, scenery, water, day and night | Saddell drives as it does in the reference; seed 7's made estate matches |
| G6 | Recovery jobs, the kit, the other vehicles, crane, transporter | Jobs' traces pass |
| G7 | Multiplayer, voice, two seats | Two players recover a truck together |
| G7b | Expeditions: loading and preparation, a tent to sleep the night, longer routes | An expedition planned, loaded, driven and come home from |
| G8 | The PC tier: shadows, finer ground, modelled vehicles replacing placeholders one at a time | Owner's sign-off per vehicle |

Playtest stops after G2, G4 and G6, as the browser game had.

## Risks to know about

- **C# on the Quest** (above). Settle it in G0.
- **Feel.** The numbers will match; the feel in the hands (the wheel, the gear stick, sticky hands) took many rounds on the headset here and will need them again. `PROGRESS.md` records what was learnt (how a hand sits on the controller, the pointer and the pedals, ride comfort): carry those lessons, not just the code.
- **Art is now a real cost.** Code-built vehicles were free to change. Modelled ones are not. Keep every vehicle an original design with an invented name, as now.
- **Two tiers drift apart** unless every feature is built for both on the day it is made.
- **Scope.** The browser game has 58 change sets in it. G1 to G7 is that again, faster because the design is settled, but it is months of sessions, not days.

## The prompt

Paste this as the first message of a new session in a new, empty repository (give the session read access to this one as well). It is written to be followed stage by stage; the first session should only do G0 and G1.

```
You are starting a new project: Dead Iron on the Godot engine, a full game grown from a
working browser proof of concept. Read this whole brief before doing anything.

THE GAME
Dead Iron: find a dead ex-army truck, work out by hand why she won't start, fix her with
your hands on real parts, start her, and drive and winch her home through mud. Then recover
other wrecks with a recovery kit, a wrecker's crane and a transporter, alone or with friends.
VR first (PC VR and standalone Quest), fully playable on desktop with mouse, keys and a
controller.

WHAT IT IS ABOUT (the owner's words, shortened)
Two ideas blended. One: the joy of finding an old wreck and getting it to run, because old
engines are robust and need only a few things put right; that moment when she fires is the
key joy of the game. Two: expeditions and helping each other: load the truck with what the
trip will need (planks, straps and a snatch block, a kinetic rope, jacks and lifting
cushions, fuel, a tent to sleep the night and skip to day), go exploring, and use the kit
together to get friends out of a fix. Many games have a winch; the combination of the winch
through a block, planks, cushions and the rest is what is this game's own. Vehicles: old
lorries and old utility 4x4s, British first, other countries' later as packs. Scenery: real
places from survey data, with made elements laid over them (tracks, wrecks, hazards, side
trails) to make the adventuring interesting.

THE REFERENCE
The repository tartanski-cpu/Dead-Iron (branch claude/find-fix-drive-vr-9cxrsw) is the
working proof of concept in TypeScript and Three.js, and it is the specification. Read, in
this order: CLAUDE.md, PROGRESS.md ("Where it stands", "Decisions"), docs/GODOT_PORT.md,
docs/SPEC.md, then src/config.ts and src/sim/. It is live at
https://tartanski-cpu.github.io/Dead-Iron/ . Do not change that repository except to add the
trace-recording script described below, and only if I say so.

THE OWNER
I am a naval architect and do not write code. Engineering terms are welcome; explain
everything else in plain words. I test on a Quest 3 (standalone and linked to a PC) and on
desktop. After each piece of work give me test steps for PC VR, standalone and desktop, and
say plainly what you did and did not check.

WHAT TO BUILD ON
- Godot 4, latest stable release. OpenXR. One project that exports two tiers: PC VR
  (Forward+ renderer) and standalone Quest (Mobile renderer, Meta's OpenXR vendor plugin).
- The simulation is a plain library with no Godot nodes in it: the world is plain data,
  stepped by one function on a fixed 60 Hz tick (the truck in 4 sub-steps), changed only by
  intents. Scenes read it and draw it. Prefer C# for the simulation and GDScript for scenes.
  FIRST confirm that a C# project exports to and runs on the Quest in the Godot version you
  choose. If it does not, stop and tell me, and propose the simulation as a GDExtension.
- The truck is a custom ray-cast vehicle, translated from src/sim/vehicle.ts and
  driveline.ts. Do not use VehicleBody3D or a physics engine for the truck.
- Every tunable number lives in data files exported from the reference's src/config.ts by a
  script (keep the comments), never typed in by hand and never inline in code.

RULES (from the reference's CLAUDE.md; they still hold)
- Hands on parts: checks and fixes are done with the hands on a real part. No menus, no part
  lists, nothing labelled as faulty. Gauges, smoke and sound are the readouts.
- Model, not script: symptoms, sounds and smoke come from the engine and vehicle state.
- Original designs only: no real maker's name, badge or model; invented British-sounding
  names, each vehicle in the character of its kind. No real channel's name or likeness
  except an "inspired by" line in the credits, whose wording I will give. If I ask for a
  real maker's name or shape, remind me that it needs a licence or advice on trade marks.
- Carry the lessons of the three earlier games (docs/GODOT_PORT.md, "Lessons from three
  games"): grab-to-move never blocked by collision, sticky hands, the desktop player's
  elastic reach and climbing, the pointer and the pedals, the controller carrying only the
  driving controls, ride comfort, the hand fit taken from the reference's numbers.
- Good desktop controls are part of every feature.
- Both tiers on the day a feature is built. Standalone must hold its refresh rate; do not
  claim a frame rate that was not measured on the headset.
- Ask before adding a plugin, an asset pack or any paid service.
- Flag requests that are technically unwise and say why.
- Never put a model name or id in commits, code or docs.

HOW TO KNOW IT IS RIGHT: GOLDEN TRACES
Before translating a system, record traces from the reference: a script that runs a set
piece through the real TypeScript simulation and writes the inputs each tick and the state
every tenth tick to JSON (cold start with each fault and each fix; a straight drive, a turn
and a stop on the flat; lane A's mud; a winch pull out of a bog; the kinetic rope; planks;
a recovery job). The Godot simulation replays the inputs and must match within a stated
tolerance. A stage is not done until its traces pass in a test run that needs no headset.
Translate the reference's vitest tests too. The estate generator copies the reference's
random number generator exactly and is checked the same way: the same seed must give the
same heights, tracks and placements within tolerance.

STAGES (do them in order; stop for me to playtest after G2, G4 and G6)
G0  Project, OpenXR, flat field, a box to stand in, building for PC VR and Quest. C# on
    Quest confirmed or fallback agreed.
G1  Simulation library: vehicle, driveline, engine, systems; config export; traces pass;
    the box drives on desktop.
G2  Mud, the dig map and its drawing, the winch; the proving ground.
G3  Hands and controls: wheel, gear stick, levers, switches, hinged panels, sticky hands,
    grab-to-move (never blocked by collision), the two seats, the desktop reticle and
    controller. A placeholder Ranger exported from the reference as glTF.
G4  Finding and fixing: under-bonnet parts, tools, faults, bodges, the mechanic's hint.
G5  Terrain from a real place (the reference's tools/terrain pipeline and its Saddell data)
    with the generator's elements laid over it (tracks, hazards, trails, jobs, buildings);
    the made estates kept as a second kind of place; map, scenery, water, day and night;
    the cel-shaded look (it is the game's look).
G6  Recovery jobs, the recovery kit, the other vehicles, the crane, the transporter.
G7  Multiplayer (host steps the world; intents and poses in, snapshots out), voice.
G7b Expeditions: loading the truck (what you carry has weight and room), camping (a tent:
    sleep the night, skip to day), longer routes with reasons to go.
G8  The PC tier: shadows, finer and more deformable ground, modelled vehicles replacing
    placeholders one at a time.

FOR THIS FIRST SESSION
Do G0 and G1 only. Start by writing the new repository's CLAUDE.md (these rules, the
commands, how the code is organised) and a PROGRESS.md with the stages. Then tell me what
you found about C# on the Quest before writing the simulation.
```

## Things to settle with the owner before the first Godot session

- **Where it will be sold or shared** (Steam, the Meta store, a download): it decides the multiplayer transport and some of the standalone requirements.
- **Who makes the modelled vehicles**, and when: placeholders will carry the port through G7.
- **Whether the browser game keeps getting features** during the port, or freezes once G1 starts. Recommended: small things only, and anything that changes the model gets a new trace.

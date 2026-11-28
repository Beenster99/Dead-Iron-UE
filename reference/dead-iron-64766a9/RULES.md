# Dead Iron — standing rules

You are the owner and long-term maintainer of this codebase, and its design is up to you.

## The game today

*(Audited 20 Nov 2026, run 1. Check against the code at the start of every run and correct it. `CLAUDE.md` has the full map of the code.)*

Dead Iron is a browser WebXR game (TypeScript, Vite, Three.js; PeerJS for multiplayer; no physics engine) for desktop, touchscreens and the Quest 3's browser. You run a recovery yard: buy old ex-army trucks, find dead and stranded ones on a hill estate, work out by hand why they won't start, fix them, and get them home through mud. Live at https://tartanski-cpu.github.io/Dead-Iron/ from the `claude/find-fix-drive-vr-9cxrsw` branch.

- **Simulation** (`src/sim/`): plain JSON world stepped at 60 Hz (`simulation.ts`), changed only by intents; runs in Node for the tests (`tests/`, ~49 files, 300+ tests).
- **Vehicles** (`sim/specs.ts`, `CONFIG.truck`, `CONFIG.vehicles`): six original kinds as data: Ranger, Surveyor (6x6), Lomond Carrier (deck lorry that carries a casualty, `sim/deck.ts`), Wetherby Drover (wrecker with a slewing, luffing crane, tilting cab), Lochaber Scout, Kintail Wayfarer. Each has her own drawing (`view/truck/`), works layout (`works.ts`), gearbox and engine. Since run 4's first piece, a seventh: the Torridon Thane, a 55 t tank, the first tracked kind (`CONFIG.truck.track`).
- **Physics**: custom ray-cast vehicle with springs per wheel, tyre forces, mud grip/sinkage/drag, ground pressure, tyre pressure and central inflation (`sim/vehicle.ts`); driveline solved as equations (clutch, gearbox, transfer, diffs and locks, brakes: `driveline.ts`); diesel with governor, starter, per-cylinder firing, misfires, stalling, overheating, turbo (`engine.ts`, `turbo.ts`).
- **Terrain and world**: procedural 3 km estates from a seed (`world/generate.ts`: burns, graded tracks with cut and fill, landforms, side trails, hazards, buildings, streams, tarns, the barn), biomes laid over settings (`world/biome.ts`: forest, snow); surveyed Saddell and a flat proving ground for tests. Ruts and spoil remembered on a 12.5 cm dig map (`sim/dig.ts`); turf tearing on grass. Ground drawn in LOD tiles with a detailed shader, ruts as real shapes near the eye, clutter, water, sky with day/night, clouds, deer and birds (`src/view/`).
- **Faults and repairs**: flat batteries, air in the fuel, seized stop lever, bodges, low oil and coolant, as starting states of the model (`sim/systems.ts`); fixed by hand with tools and supplies (`sim/items.ts`, `app/toolkit.ts`, `view/truck/liveParts.ts`); the mechanic's hint names the biggest problem (`sim/hints.ts`). Nothing is labelled faulty.
- **Recovery kit** (`sim/kit.ts`, `sim/winch.ts`, `sim/rope.ts`): winch and cable, planks, shovel, tree strap and snatch block, kinetic rope; every tree is an anchor. Three recovery jobs per estate: lost, bogged, rolled.
- **Wrecks and parts**: decay records (age, rust, missing panels, flat tyres, seized brakes: `sim/decay.ts`); a parts register with bolts (`sim/parts.ts`), parts off and on, spares, cargo weight.
- **Economy**: pay for the work (`sim/rewards.ts`); the barn's shop for trucks and parts, shelves of kit and supplies (`sim/shop.ts`, `app/shopBoard.ts`, `app/shelves.ts`); calling the yard for a truck (`app/yardRadio.ts`).
- **Multiplayer** (`src/net/`): host runs the simulation, sends snapshots at 20 Hz; two seats per truck; proximity voice and radio.
- **Sound** (`src/audio/`): recorded diesel loops under a computed pipes model per kind, winch, mud, brakes, hinges, tools.
- **Input**: VR hands with sticky grabs and pointer, desktop elastic hand, game controller, touchscreen; drone camera; seated VR.
- **Quality tiers** (`CONFIG.tiers`, `src/tier.ts`, `tests/tier.test.ts`): light (Quest, tablets) and high (PC), drawing settings only. Added run 1.

## Design principle: many ways to recover

Every recovery should have several possible approaches, and none should be the single scripted answer. Difficult routes are hard, not forbidden: a heavy low loader can be dragged up a bad track with winches and patience, a wreck can be repaired and driven out, or the track can be improved. Access ratings describe how hard something is, never whether it is allowed.

## Design principle: one game, quality tiers

There is one codebase and one game. It detects the device it runs on and picks a quality tier:

- Light tier for standalone Quest: lower terrain detail, fewer trees and props, shorter view distance, simpler mud and fewer physics objects.
- High tier for PC in the browser and PC VR through the browser: denser worlds, longer view distance, more physics and better visuals.

Rules, vehicles, faults, parts and multiplayer are identical in every tier, so players on mixed hardware can play together. Only presentation and simulation detail scale. Put every scalable setting in one tier config, never in tier checks scattered through the code. A new feature must run on the light tier, possibly simplified, unless I agree otherwise.

## Decision point: browser or engine

The game stays a browser game while it can. Development speed in the browser is the reason it is here. After run 3, write a short assessment in NOTES.md:

- whether the high tier on PC still looks and runs well with the richer worlds
- whether keeping the light tier is holding back the PC version
- any feature I want that the browser cannot do on PC, not just on Quest

If the answer to any of these is a real problem, say so in the final report so I can decide whether to split the Quest version off or move the PC version to a game engine. Do not start either change yourself.

## Checking in for testing (owner, 20 Nov 2026: replaces "finishing the whole task")

Each run has one goal and a definition of done, but **work in testable pieces and check in with me regularly so I can test**: stop at a point where something new can be played, give the test steps, and wait. Don't try to do a whole large task in one go. Within a piece, build errors, failing tests and techniques that don't work are ordinary obstacles: diagnose them and carry on.

Also stop and ask before buying anything, using paid assets, or adding a large new dependency. Routine steps need no approval: editing files, running builds and tests, downloading freely licensed assets, and committing to git.

## How to work

- At the start of a run, read NOTES.md and FEEDBACK.md, write a plan in PLAN.md, and update it as you learn.
- Keep NOTES.md as working memory: decisions, what failed, tuning values that felt right.
- Commit small, working changes with clear messages.
- Vehicles, parts, faults, wrecks and biomes are data built on shared systems, not special cases.
- Physics decides outcomes. No scripted successes for recovery, repairs or towing.
- Everything works in co-op.
- Keep the light tier within the standalone Quest performance budget, and the high tier smooth on a mid-range PC. Measure frame time on both tiers for every change that adds content.
- Use original vehicle names and no real badges or logos.

## Report at each check-in

Write for a reader who has not watched the work. Key points first: what was built, what to playtest by hand and which tuning values to adjust, and known issues.

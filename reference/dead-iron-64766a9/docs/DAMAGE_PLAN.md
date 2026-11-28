# Dynamic damage: a plan

The owner (21 Nov 2026), after rolling a truck down a big hill: "I'd like a plan for dynamic damage ... I want to see crumpled body panels after such a fall."

**Status (22 Nov 2026): DD1 and DD2 are built (change set 162).** The owner's answers: "somewhat forgiving dents"; for VR, you cannot see her outside from the cab, and a stutter mid-tumble goes unseen; "do dents and crumples first" (DD3, what a hit breaks, waits). What was learnt building them is at the end.

This was the plan as written before building. It says what exists to build on, what the model has to add, how it would be drawn, what damage should do to the truck beyond its looks, the stages, what it costs on the Quest, and the questions for the owner.

## What there is now

**The drawing side mostly exists.** Wrecks are already dented (`view/truck/wreckage.ts`, change sets for D2 and R5):

- A **dent** is a point on her (design frame), the direction into her there, a radius and a depth. `pressDents` presses it into every shape within reach as a smooth hollow, deepest in the middle and nothing at its edge. Every vertex moves by where it is alone, so parts that meet stay met (no cracks open), panels keep their thickness, and it works on any kind without naming parts.
- Dents are pressed into her body, glass, doors, bonnet panels and lid (`TruckView.showDecay`, the `dentable` meshes), and into her far baked shape.
- **A part that comes off keeps its dents** (`PartLook.dents` names the truck it was first dented on; `DENTS` in `wreckage.ts` holds each truck's list).
- **The hammer and dolly beat dents out** (run 3, S2: `flat` per surface cell, `dentOf`, `dentScale`): restoration already handles dented panels.

**What is missing is the cause.** A wreck's dents are dealt once from her decay record's random seed, in the view. Nothing in the model notices a hard hit, so a truck that rolls down a hill gets up as smooth as before.

**What the model knows of a hit** (`sim/vehicle.ts`): her body touches the ground at 14 points (`CONFIG.truck.body.points`: bumper corners, tail corners, roof corners, front of the bonnet, the axle housings), each a stiff spring with friction. Trees and posts push on her rub points at bumper height (`BUMPER_POINTS`). The force at each, and how fast that point was closing on the ground, are worked out each step and then thrown away. Fourteen points are enough to roll her over but too few to say *where* a panel was hit: a roll would only ever dent the four roof corners.

## The model: what counts as a hit

**1. A damage skin per kind.** A denser set of points over her outside, used to find where she was hit. These points do not push her (her 14 contact points still do that, so the physics does not change). About 60 to 100 per kind, worked out from her outline in her config (her body's half-width, roof, ends and bonnet line, like the hull points that already float her in water: `hullOf` in `vehicle.ts`). Each point carries the outward direction of the skin there.

**2. A hit is energy, not a script.** Each step, for each skin point below the ground (or inside a tree's or another truck's outline), take the speed it is closing at along the ground's normal. A hit is the first step a point goes in faster than `damage.threshold` (about 2.5 m/s, a drop of 30 cm). The energy taken by the panel there is a share of her kinetic energy along that direction:

  E = ½ · m_share · (v_n² − v_threshold²)

where `m_share` is her mass divided among the points touching at once. The dent's **depth** goes as the energy over the panel's stiffness (`depth = E / (k_panel · area)`, capped by how deep the panel can go before it meets what is behind it) and its **radius** with the contact patch (larger for a broad flat landing, smaller for a corner or a rock). A naval architect will recognise it: a plastic crush with an energy balance, one stiffness number per kind of panel (`sheet`, `frame`, `roof`), and a threshold below which the panel springs back.

**3. Rocks and trees hit harder than grass.** The ground's own hardness (soft ground gives way, the softness map already says which) takes some of the energy: a fall into a bog dents less than a fall onto the hill track's rockfalls (`Region.rocks`, which the wheels already treat as solid).

**4. Where it is kept.** In the world state, so every player sees the same dents and a save would carry them: `TruckState.dents: { at, into, r, depth, crease? }[]` in her design frame, at most `damage.most` (about 40), nearby hits merged into one deeper dent. The host makes them (as it steps the model) and they go to joiners with the snapshot. **A wreck's dents from her decay move here too**, dealt once when she is made, so there is one kind of dent, not two: `DENTS` in the view becomes a reading of the state.

**5. Sound.** Each hit sends a `crunch` event (its size with the energy), drawn from the impact itself: a deep sheet-metal crump, glass on top when a pane goes. This would make a roll sound violent instead of silent.

## The drawing: crumpled, not dimpled

One smooth hollow per hit looks like a hail dent. A fall should look crumpled. Three additions to `pressDents`, all still "each vertex moved by where it is", so nothing cracks:

- **Crumple**: a hit's hollow broken up by a few smaller hollows scattered over its patch (from the hit's own seed), so a landed corner looks folded rather than spooned.
- **Creases**: a fold line across the dent (a ridge where the sheet buckled), along the direction she was sliding.
- **Crush**: a big flat-bottomed dent for a roof or a bonnet landed on squarely: the panel pushed down level, its edges folded.

**When it is redrawn.** Pressing dents into her whole body (60,000 points on the Ranger) takes a few milliseconds on a PC; on the Quest perhaps 30 to 50. It is done only when her dents change, at most a few times a second while she tumbles, only for points within reach of the new dent (a box test first), and the far baked shape is made again after she comes to rest.

## What damage does to her (model, not script)

Looks first; but in this game the gauges, smoke and sound are the readouts, so a bad fall should also break things the model already understands. Each is a fault in the fault model (`sim/faults.ts`, with its mechanic's line, its `needs` class, and nothing that names it), set by where the energy went:

| Where the hit was | What it can do | Fixed by |
|---|---|---|
| A pane of glass in reach | the pane breaks (already drawn as "gone" for wrecks) | a new pane from the board (they are register places) |
| A lamp | the lamp is gone | a new lamp |
| A door or bonnet panel's edge or hinge | it **jams**: won't open | the hammer on its edge, or a bar; or a new panel |
| The radiator (a nose landing) | it **leaks** (the existing fault) | the radiator off and on, or a rebuild kit |
| A front wheel (a heavy side hit) | the **steering is bent**: the wheels toe out, she pulls to one side | a new wheel; later, the axle |
| The cab roof (a crush) | headroom: in VR the roof comes down toward your head | the hammer from inside, or a new cab (later) |
| The engine bay (a deep nose crush) | the fan in the radiator (noise, overheat), oil or fuel line knocked | in the stage after this plan |

Thresholds would be set so that a hard landing breaks glass and dents panels, and only a real roll does the mechanical things.

**Physics.** A crushed roof or nose is drawn lower, and her contact points there move in with it (a crushed truck sits differently on her roof). Optional; nothing else of her handling changes from looks alone.

## Getting her straight again

Most of it is built: the hammer and dolly beat dents out cell by cell (run 3, S2), and parts can be swapped from the board. Two additions:

- **Pulling a dent with the winch** (real panel beating, and it fits this game): a chain from the dent to a tree or another truck, the winch takes it out a bit at a time. The dent's depth goes down with the pull's work.
- **The board sells straight panels** for any register place, as it does now.

## Stages (each a check-in for testing)

| | Stage | What the owner can test |
|---|---|---|
| **DD1** | **Hits in the model, and their sound.** The damage skin, the energy rule, `crunch` events, the engineer's readout showing the last hit's speed and energy. Tests: a drop from 0.2 m makes nothing, from 1.5 m makes hits at the right corner; a roll down a slope makes hits on her roof and sides. | Roll her down the hill and **hear** it; the readout shows where and how hard. |
| **DD2** | **Dents in the world state and drawn.** `TruckState.dents`, made by the host, sent to joiners; drawn with crumple, creases and crush; a wreck's decay dents moved into the same list; redrawn only when they change. | **The owner's ask:** roll down the hill and see her crumpled; a co-op friend sees the same. |
| **DD3** | **What it breaks.** Glass, lamps, jammed doors and panels, the radiator, bent steering, as faults with mechanic's lines and job classes. | A bad landing breaks the screen and a lamp; a nose-first drop makes her leak; the mechanic says what is in the way. |
| **DD4** | **Straightening her.** Pulling a dent with the winch; repaired dents stay out; the board's panels. | Get her straight and back to work. |
| **DD5** | **Tuning and the Quest.** Thresholds felt in play; a cap on dents per truck by tier (the light tier merges more); redraw time measured; the far shape. | The headset's frame rate through a roll (the readout's line). |

DD1 and DD2 are what the owner asked for; DD3 to DD5 follow if he wants them.

## Costs and risks

- **Quest**: the redraw is the cost. Bounded by redrawing only changed areas, only when dents change, and the tier's cap. To be measured on the headset at DD5.
- **Simulation**: the skin is detection only (no forces), 60 to 100 ground-height lookups per truck per step while she is moving, none while she sleeps (`Simulation.idle`). Cheap next to what she already does.
- **Network**: a dent is seven numbers; a truck rolling makes a few a second at most.
- **Restoration's surface cells** (run 3) are worked out from her undented shape and stay valid: a dent moves the surface, not which cell is which.
- **Risk**: thresholds too low and every kerb dents her; too high and a roll is clean. DD1's readout is how to set them before anything is drawn.

## Questions for the owner

1. **How fragile?** Realistic (a 1 m drop onto rock dents a wing; a roll wrecks the cab), or forgiving (only real rolls and tree strikes mark her)? A setting on the first page is possible.
2. **Looks only, or also faults?** Should DD3's breakages (glass, jammed doors, leaking radiator, bent steering) come with the dents, or only dents first?
3. **Does damage cost money?** The yard could pay less for a truck brought home battered, or charge to straighten a bought one.
4. **Truck against truck**: should two trucks colliding dent each other (the same rule, with their outlines)?
5. **Your own trucks and wrecks alike?** A wreck already dented by her decay: should new hits add to hers (yes in this plan)?

## As built (DD1 and DD2, change set 162)

- **The skin** is per kind in `CONFIG.damage.skins`: her outline as stations (z, top, half-width, bottom), written from her drawing's measurements. The tank has none (armour). Points every `spacing` (0.35 m): 70 to 200 a kind.
- **The impact speed is the speed before the tick.** Her body's contact springs are so stiff that within one tick they all but stop her; measured after it, a 2 m fall read 4 m/s instead of 6. `stepDamage` is given her speed and turning as the tick began.
- **Forgiving:** `threshold` 4 m/s (a 0.8 m drop onto hard ground), `share` 0.5, `crush` 20 kJ per m per tonne. A 2 m drop on her roof dents it 5 to 10 cm; a hard roll at 8 m/s, 10 to 17 places up to 16 to 24 cm (merged dents may reach 1.5 times `deepest`).
- **Her panels had nothing to press.** A cab roof is a few big flat faces with points only at its corners: a dent in its middle moved nothing. Wherever a dent reaches, faces it pushes face-on are cut in two across their longest edge until the pieces are under a third of the dent's width (`look.edge`, 5 to 10 cm); faces edge-on, and everything a dent does not reach, are left whole. A dent moves nothing at its edge, so nothing opens where cut faces meet whole ones. Wrecks' old dents get the same, so they show properly now too.
- **Cost (measured on a PC, in Node):** a Ranger after a hard roll goes from 15,000 triangles to about 47,000, and pressing them again takes about 0.13 s, at most every `look.redraw` (0.5 s) while new knocks come, never while you sit in her in VR. A Ranger wreck shown for the first time takes about 0.25 s (with the once-a-kind settling) and has about 44,000 triangles near; far off, her baked shape is drawn without the fine cuts. **Not measured on the Quest.**
- **Not built:** dents from another truck, or from a winch line; the wreck's decay dents are still dealt in the view, not moved into her knocks; DD3 to DD5.

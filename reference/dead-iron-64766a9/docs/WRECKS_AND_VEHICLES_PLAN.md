# Wrecks that differ, more vehicles, and something to carry them on: a plan

The owner, 10 November 2026: a procedural damage model "for this truck and any future trucks, so that when you find a wreck, it can look different ... sometimes they're in quite good condition. Sometimes there's doors missing, the bonnet is missing, large body panels are rusted through ... but usually having wheels and tires on them so that ... you can actually drive it, which is like the fun part." Then more vehicles (a heavy recovery truck, a six-wheeled recovery tractor), and later "more modern trucks to transport the wrecks around ... a low loader trailer ... or a more simple one with just a simple loader on the back. It's going to take several steps."

This is the plan. Nothing in it is built yet.

## One thing to settle first: names

The game's standing rule is original designs only: no real maker's name, badge or model. The two vehicles asked for by name are real makes and models, so they cannot go in under those names or with their badges and exact looks. What can go in is **a truck of that kind**: the same job, layout, size and period, drawn for the game and given a name of its own, as the present truck is "a generic ex-army 4x4 of the 1960s". That is what this plan means by:

- **the heavy six** — a 1950s bonneted 6x6 recovery tractor: long bonnet, big slow engine, a 15 tonne winch, a jib over the back;
- **the wrecker** — a 1960s-70s forward-control (cab over the engine) 6x6 recovery truck with a slewing crane.

The owner should name them. The same goes for the channel the idea comes from: it is not named anywhere in the game or its documents.

## Where the code stands (what makes this easy, and what makes it hard)

**Easy:**
- Each truck already has her own body material, and rust is already a number on it (`weathering`, 0 as new to 1 abandoned). Two trucks can already be rusted differently by changing one line.
- A fault is already only a starting state (`Condition`): a wreck's mechanical state can be dealt from a seed just as its looks are.
- Estates already place wrecks (`Region.lost`, `Region.jobs`) and the simulation already runs several trucks, lets them sleep, and ends the game when they are home.
- Doors and bonnet side panels are already their own parts.

**Hard:**
- **There is one truck in the code, not a kind of truck.** Her numbers are `CONFIG.truck` and are read directly in about 70 places across the simulation, the view and the sound; her shape's numbers are constants in `view/truck/layout.ts`. A second vehicle needs every one of those to ask "which vehicle?" first.
- **Four wheels are assumed** in the vehicle model, the driveline's equations and the view. A six-wheeler needs a third axle through all three.
- **The body is one merged shape** (for the Quest's sake). A missing wing or bed side means the body must be put together per truck from named panels, instead of once for all.
- **One rigid body per vehicle, and no joints.** A trailer is a second body hitched to the first; a truck carried on another's deck is a body resting on a moving body. Neither exists. This is the biggest piece of new physics in the plan, and the plan puts it last and offers a cheaper first form.

## Part 1: the decay model

### What it is

A wreck is described by a small record, dealt from a seed when the estate is made, and kept in her state so every player sees the same wreck:

```
decay: {
  seed      a number: everything below comes from it
  age       0 a good runner .. 1 thirty years in a hedge
  missing   which panels and fittings are gone
  holes     which panels are rusted through, and how far
  paint     which of a few liveries she wore, and how faded
  tyres     each tyre: sound, soft, or flat (never missing)
  growth    how much has grown on and round her
  trouble   the mechanical faults she has (2 to 5 of the pool, more with age)
}
```

**Age drives the rest.** A young wreck has her panels, sound tyres and one fault. An old one has lost doors and bonnet panels, has holes in her wings and bed sides, sits on soft tyres with moss on her and a tree through her bed, and has four things wrong. The seed decides *which* panels, *which* faults. Wheels and tyres are always there, as the owner asks: a tyre can be flat, never absent.

### What can be missing (per vehicle: each kind lists its own)

For the present truck: each door, each bonnet side panel, the bonnet top, each front wing, the bed's sides and tailgate, the canvas hoops, the windscreen panes and door glass (gone or broken), each headlamp, the mirrors, the exhaust stack, the spare wheel, the bumper (or hanging by one end), the seat cushion. Nothing she needs to run and drive is on the list: no engine, wheels, steering or driveline.

### What it changes in the driving

Looks first, but some of it should bite, lightly:
- **Soft and flat tyres**: more drag, less grip, a lean. Pumped up with a new tool (a foot pump or an air line from the working truck).
- **Seized brakes** on an old one: she drags a wheel until they are freed (driven off, or the drum tapped).
- **No bonnet panels**: nothing (she runs cooler, if anything). **No windscreen**: nothing yet (it will matter with weather). **No door**: you can see the front wheel without leaning out.
- **The faults** are the present pool, and new ones as they are built (a slipping clutch, a leaking radiator, a stuck injector, perished fuel hose). Each needs its line from the old mechanic, as now.

### How it is drawn, cheaply

- **Missing panels**: the body is assembled per truck from named panels, leaving out the missing ones, and still merged into one shape per truck: one draw call, as now. Cost: each truck holds her own copy of the shape (a few megabytes each; four trucks is fine).
- **Rusted through**: the rust picture already knows where paint has gone; past a threshold on a holed panel the surface is simply not drawn, so you see through it. Holed panels need their inner faces drawn too (a little more to draw on those panels only).
- **Paint**: a tint per truck from a few liveries (army green, sand, a faded civilian blue or red), and fade with age.
- **Growth**: moss as a second tint from the top down (the mud works the same way from the bottom up); bushes and a sapling placed round her by the estate's maker.
- **Flat tyres**: the wheel sits lower and the tyre's foot is drawn squashed.

### Where she is found

The estate's maker gets more kinds of place to leave a wreck, each with its own way of being hard to get out: **in a barn** (an open-fronted building, things piled against her), **in the bushes** (overgrown, a tree to cut or pull round), **in a ruin**, **in the burn**, **nose down in a ditch**, as well as the present bog, bank and hill. Age goes with place: barn finds are the good ones.

### Steps

| Step | What you get | Size |
|---|---|---|
| **D1** | Every wreck on an estate looks different: age, rust, paint, missing doors and bonnet panels (the parts that are already separate), faults dealt by age. The map's notes say what kind of find. | Small |
| **D2** | The body in panels: wings, bonnet top, bed sides, hoops, glass, lamps, stack, bumper can be missing or hanging. Rusted-through holes. | Medium |
| **D3** | Tyres soft and flat, the pump; seized brakes; moss and growth; barn, bushes and ruin finds. | Medium |
| **D4** | New faults for the pool (clutch, radiator, hose, injector), each with its parts to work on by hand. | Medium, and open-ended |

## Part 2: more than one kind of vehicle

### V1: "which vehicle?" (nothing to see)

Every number that is now `CONFIG.truck` and every shape constant in `layout.ts` moves into a **vehicle's description**: mass and balance, axles and wheels, springs, engine, gearbox, winch, where the seats, controls, tow points and working parts are, and the function that draws her. A truck's state says which description she is. The simulation, the view and the sound ask for it instead of reading `CONFIG.truck`.

This is a large, dull, risky change with no visible result, and it is the door everything else in Part 2 goes through. The 155 tests are what make it safe: they must all pass unchanged at the end. **It should be done on its own, with nothing else in the same change set.**

### V2: a third axle

Six wheels through the vehicle model (two more springs and tyres), the driveline (a rear bogie: two driven axles, with or without a lock between them) and the view. Tested on a stretched test vehicle before any new truck is drawn.

### V3: the heavy six

A new vehicle drawn in the same way as the present one (chassis, bonnet, cab, body, running gear in modules), with her own engine (bigger, slower), gearbox, a 15 tonne winch, and her own cab layout. First as a tractor with a winch and a ballast body; her **jib** comes in V5.

### V4: the wrecker

Forward control changes the cab and where the engine is worked on (under a lifting cab floor or side hatches), so the finding-and-fixing parts need their places for her. Otherwise as V3.

### V5: cranes

A jib that lifts: a hook on a hoist, the jib slewed and raised from controls, lifting one end of a casualty so she can be towed on two wheels (a suspended tow), or lifted bodily if light. In the model this is the winch's cable from a point high above the deck, which the present cable and towing code mostly does already; the new part is the controls and the load coming off the ground.

**Built (change set 46, 11 Nov 2026): the Wetherby Drover, V4 and V5 together.** A six-wheeled wrecker on the Surveyor's frame with a slewing, luffing jib and the winch's cable over its head as the hoist; a suspended tow works, by the towing code as it stood, with only the cable's leaving point new (`jibHead`). **Her cab over the engine: built (change set 47)**, as the Ranger's cab moved forward and up in one piece (`CONFIG.truck.cabShift`), her engine reached through side hatches. **A cab drawn for her: built (change set 48)**, `view/truck/droverCab.ts`, with the controls kept where a Ranger driver's hands expect them. Still to do: the Surveyor's fixed A-frame does not lift; lifting a light casualty bodily is untried.

### What it costs to run

Each kind of vehicle is another large shape to hold and another cab to draw near to. On the Quest only the truck you are in and the nearest one or two should be at full detail, as now. Each new kind is also several days' worth of drawing in code, on the present truck's evidence.

## Part 3: something to carry the wrecks on

### T1: the simple one first: a rigid recovery lorry with a deck

A flat or tilting deck, ramps, and a winch at its head. You winch the casualty up the ramps; once she is on the deck and her wheels are chocked she is **carried**: she stops being simulated on her own and rides as part of the lorry (her weight added to it) until she is winched off. That avoids a body resting on a moving body, which the model cannot do, and gives the whole of the job that matters: line up, winch on, drive home with the weight high and far back, unload.

**Built (change set 42, 11 Nov 2026): the Lomond Carrier.** A fixed deck with a sloping tail and two folding ramps, the winch at the headboard. As planned she is carried, not simulated, once on the rails (`src/sim/deck.ts`); the difference from the wording above is that she is taken by the rails at the FOOT of the ramps, not at the top, because climbing them by forces would need the same body-on-body contact. No chocks to place by hand yet: at the headboard she is held. PROGRESS.md change set 42 has the rules and what is not modelled.

### T2: the articulated low loader

A tractor unit and a trailer are **two bodies joined at a hitch**. That needs a joint in the vehicle model, the trailer as a vehicle with no engine, reversing with it (which is hard for players, and that is the fun), and coupling and uncoupling by hand. It is the largest single piece of new physics in this plan and should come only after T1 has shown the carrying is worth it.

## Order, and what I recommend

1. **D1** next: a small step, and every estate's wrecks stop being the same three trucks. It needs nothing from Part 2.
2. **D2**, then **D3**: the decay becomes the thing the owner described.
3. **V1** on its own.
4. **V2**, **V3** (the heavy six).
5. **T1** (the rigid lorry), since by then there are wrecks worth carrying and a model that knows about more than one vehicle.
6. **V4**, **V5**, **T2**, **D4** as wanted.

The order between "more decay" and "more vehicles" is the owner's taste. The one fixed thing is that V1 comes before any new vehicle.

## The owner's answers (10 November 2026), and what follows from them

1. **Names:** "just make up British-sounding names for these brands", and "keep the design as close as you legally can because there's something special about those older designs". So: each vehicle keeps the layout, proportions, period and character of its kind, under an invented maker and model name, with no real badge, lettering or grille emblem. Names proposed (not yet checked against real makers: to be checked before they go on a vehicle): the present 4x4, **Tarbert Ranger**; the heavy six, **Carrick Surveyor**; the wrecker, **Wetherby Drover**.
2. **A credit:** "inspired by" the owner's favourite recovery channel may go in the credits, and only there. Its exact name is wanted from the owner so it is spelt right.
3. **Missing parts stay missing** for now. The game is to get her running and drive her back, **or tow or carry her back, which counts**. Fixing her up properly earns extra credit at the end (to be built with the end-of-game tally).
4. **Two or three wrecks an estate**, as now.
5. **The decay model is agreed; D1 first.** Built: change set 37.
6. **"Prepare the game for multiple trucks"**: step V1, next but one.
7. **The poly count with three players, each with a truck, and three wrecks.** The owner: "you might need to do some clever stuff, like you've done in the boat game, where you merge the draw calls, you bake it, until ... you need to interact with it." This becomes a step of its own, before more vehicles:

### L1: a far truck as one baked shape

Now a truck that is not yours and not near is drawn without her small parts, but still as about a dozen pieces (body, glass, four wheels, axles, springs, shafts, doors, panels). **L1:** beyond a set distance, and for every wreck nobody is at, she is drawn as **one merged shape with one material**, made once from her parts as she stands (her decay included), wheels and all; a simpler shape again further off. She becomes the full truck when someone comes near or she moves. Six trucks far off then cost six draw calls instead of seventy. It needs the body in panels (D2) to be done first, or done with it, since both build the body per truck.

**The order now:** D1 (done, change set 37) · D2 with L1 (done, change set 38) · V1 (done, change set 39) · D3 (done, change set 40) · V2, V3 (done in a first form, change set 41: the Surveyor shares the Ranger's cab and front) · T1 (done, change set 42: the Lomond Carrier) · V4 and V5 (done in a first form, change set 46: the Wetherby Drover and her crane) · the rest.


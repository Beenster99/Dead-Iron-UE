---
id: board-charts
title: The board's charts
section: Diagnosing faults
order: 4
keywords: board, fault-finding, chart, charts, whiteboard, job card, why we ask
---
Every chart on the fault-finding board ([[board]]), whole: for each thing she can do, the suspects, what each part does, and every question the board can ask, with why we ask it and what each answer leaves suspected. The board asks them one at a time, best first. This page is printed from the board's own charts, so the two always agree.

## She won't start

She won't turn over, or turns over and won't fire, or fires and dies.

| Suspect | What the part does | How to fix |
|---|---|---|
| Flat batteries | The two 12 V batteries store the charge that turns the starter and lights the lamps. Old ones lose the strength to hold it. | [[diagnose-electrics]] |
| Seized starter | The starter motor throws a small gear into the flywheel's teeth and turns the engine until she fires. Rusted solid, it clunks and turns nothing. | [[diagnose-electrics]] |
| Worn starter | The starter motor's carbon brushes carry current to its spinning armature. Worn short, it turns the engine too slowly to fire. | [[diagnose-electrics]] |
| Damp starter | The starter and dynamo sit low on the engine. After a ford they stay wet, and current leaks away across them. | [[diagnose-electrics]] |
| Dry tank | The tank holds her fuel. A dry tank lets air into the line behind the last of it. | [[diagnose-fuel]] |
| Air in the fuel line (diesels only) | The lift pump draws fuel from the tank through the filter to the injection pump. A diesel's injection pump can't push air, so one bubble in the line stops her. | [[diagnose-fuel]] |
| Water in the fuel filter | The fuel filter's glass bowl catches water and dirt before they reach the injection pump. Water collects at the bottom until it is drained. | [[diagnose-fuel]] |
| Seized stop lever | The stop lever on the injection pump shuts the fuel off when the cab's stop knob is pulled. Rusted at stop, it never lets fuel through. | [[diagnose-fuel]] |
| Worn engine | Piston rings and valves seal each cylinder so the air can be squeezed hot enough to light the fuel. Worn, the squeeze leaks away. | [[diagnose-engine]] |
| Seized engine | The crankshaft turns in its bearings on a film of oil. Run dry or rusted after years, the engine seizes solid. | [[diagnose-engine]] |
| Drowned engine | The air intake feeds the cylinders. Below the water line it drinks water instead, and water can't be squeezed: the engine locks. | [[diagnose-engine]] |
| Fouled spark plugs | Each spark plug makes the spark that lights the petrol in its cylinder. Coated in oil and soot, the spark shorts away instead of jumping the gap. | [[diagnose-electrics]] |
| Burnt-out glow plugs | Glow plugs heat each cylinder before a cold start, so the first squeeze is hot enough to light the diesel. | [[diagnose-electrics]] |

Q: Get in, master switch on, and press the starter. What does she do?

> Why we ask: The starter is the first test of all: whether she turns, how fast, and whether she fires splits starting trouble into electrics, fuel and the engine itself.

| Answer | Still suspected |
|---|---|
| Nothing turns: a click, a clunk or nothing | Flat batteries, Seized starter, Damp starter, Seized engine, Drowned engine |
| She turns over slowly and won't fire | Flat batteries, Worn starter, Damp starter |
| She turns over well but never fires | Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Fouled spark plugs, Burnt-out glow plugs |
| She fires, then dies or runs rough and stops | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, Burnt-out glow plugs |
| She starts and keeps running (a sound truck) | Damp starter, Dry tank, Worn engine, Fouled spark plugs, Burnt-out glow plugs |

Q: Open the battery locker and put the multimeter on her terminals. What does it read?

> Why we ask: Two 12 V batteries in series make 24 V. A sound pair reads a little over 24 V at rest; under it they can't turn a big diesel.

| Answer | Still suspected |
|---|---|
| 24 V or more (a sound truck) | Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |
| Under 24 V | Flat batteries, Damp starter |

Q: Keep the meter on her batteries while a mate presses the starter. What do the volts do?

> Why we ask: A tired battery can read fine at rest and collapse the moment the starter pulls 500 amps from it. Good batteries dip a little and hold.

| Answer | Still suspected |
|---|---|
| They dip a little and hold (a sound truck) | Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |
| They collapse towards nothing | Flat batteries, Damp starter |

Q: Watch her exhaust stack while she turns over. Any smoke?

> Why we ask: Smoke while cranking means fuel is reaching the cylinders and being squirted in, even if it doesn't catch. No smoke at all means no fuel is getting there.

| Answer | Still suspected |
|---|---|
| Puffs of white or grey smoke (a sound truck) | Flat batteries, Worn starter, Damp starter, Dry tank, Water in the fuel filter, Worn engine, Fouled spark plugs, Burnt-out glow plugs |
| No smoke at all | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Seized engine, Drowned engine |

Q: Take the filler cap off her tank and look in (don't trust the gauge on an old truck). Is there fuel?

> Why we ask: Fuel gauge senders stick on trucks that have stood. Looking in the tank is the only sure way.

| Answer | Still suspected |
|---|---|
| Fuel in the tank (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |
| Dry, or only a splash in the bottom | Dry tank |

Q: Bonnet open: crack the bleed screw on the fuel filter's head with the torque wrench and give the hand primer a few strokes. What comes out?

> Why we ask: A diesel's injection pump can't push air. Bleeding shows whether solid fuel reaches the filter: air means it must be bled, solid fuel means the fuel side is fine to there.

| Answer | Still suspected |
|---|---|
| Solid fuel, no bubbles (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |
| Air hisses out, or froth | Dry tank, Air in the fuel line |
| Nothing: the primer sucks nothing up | Dry tank |

Q: Bonnet open: look at the fuel filter's glass bowl. What do you see?

> Why we ask: Water is heavier than diesel and settles at the bottom of the bowl as a clear layer under the fuel. Water won't burn, so a slug of it stops her.

| Answer | Still suspected |
|---|---|
| Just clean fuel (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |
| A layer of water under the fuel | Water in the fuel filter |

Q: Have a mate push the cab's stop knob in and out while you watch the lever on the side of the injection pump. Does it move?

> Why we ask: The stop knob pulls a lever on the pump that shuts the fuel off. On a truck that has stood for years the lever can rust solid at stop, so no fuel is ever injected.

| Answer | Still suspected |
|---|---|
| The lever follows the knob (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |
| The lever doesn't budge | Seized stop lever |

Q: Bonnet open: look at her starter motor and dynamo. Dry, or beads of water?

> Why we ask: After a ford, water on the starter and dynamo lets current leak away: the starter turns weakly and the batteries run down overnight.

| Answer | Still suspected |
|---|---|
| Dry (a sound truck) | Flat batteries, Seized starter, Worn starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |
| Beads of water on them | Damp starter |

Q: Put a bar on the crank pulley and try to turn the engine by hand. Does it go round?

> Why we ask: This takes the starter out of it. If the engine turns by hand, the trouble is in the starter; if it won't budge, the engine itself is locked.

| Answer | Still suspected |
|---|---|
| It turns, stiffly but steadily (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Fouled spark plugs, Burnt-out glow plugs |
| It won't budge | Seized engine, Drowned engine |

Q: Open her cylinders (crack the injector pipe nuts, or on a petrol engine take the plugs out) and turn her over. Does anything spurt out?

> Why we ask: Water can't be squashed. Drawn in through the air intake in deep water, it fills the cylinders and locks the engine. Opened up, the water has somewhere to go.

| Answer | Still suspected |
|---|---|
| Nothing but air or fuel (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Fouled spark plugs, Burnt-out glow plugs |
| Water spurts out | Drowned engine |

Q: Screw a spark plug out with the torque wrench and look at its tip. What is it like?

> Why we ask: A plug's tip tells how its cylinder burns. Tan and dry is healthy; black, wet and oily means the spark is shorting away and the cylinder isn't firing.

| Answer | Still suspected |
|---|---|
| Tan and dry (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Burnt-out glow plugs |
| Black, wet and oily | Fouled spark plugs |

Q: Put the multimeter across each glow plug in turn. Do they all show a reading?

> Why we ask: A glow plug is a little heater in each cylinder for cold starts. A burnt-out one is an open circuit: the meter reads nothing across it.

| Answer | Still suspected |
|---|---|
| Every one reads (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs |
| Some or all read nothing | Burnt-out glow plugs |

Q: Screw the compression tester into a cylinder in place of its plug or injector and turn her over. Do the same for each. What does the worst one read?

> Why we ask: A diesel fires on the heat of squeezed air alone. Worn rings or valves let the squeeze leak away, so she spins freely and won't fire cold, and burns oil when she runs.

| Answer | Still suspected |
|---|---|
| All about the same, near full (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |
| Well down on one or all | Worn engine |

## She runs badly

She starts but misfires, smokes, lacks power or dies.

| Suspect | What the part does | How to fix |
|---|---|---|
| Dry tank | The tank holds her fuel. A dry tank lets air into the line behind the last of it. | [[diagnose-fuel]] |
| Air in the fuel line (diesels only) | The lift pump draws fuel from the tank through the filter to the injection pump. A diesel's injection pump can't push air, so one bubble in the line stops her. | [[diagnose-fuel]] |
| Water in the fuel filter | The fuel filter's glass bowl catches water and dirt before they reach the injection pump. Water collects at the bottom until it is drained. | [[diagnose-fuel]] |
| Worn engine | Piston rings and valves seal each cylinder so the air can be squeezed hot enough to light the fuel. Worn, the squeeze leaks away. | [[diagnose-engine]] |
| Fouled spark plugs | Each spark plug makes the spark that lights the petrol in its cylinder. Coated in oil and soot, the spark shorts away instead of jumping the gap. | [[diagnose-electrics]] |

Q: Get in, master switch on, and press the starter. What does she do?

> Why we ask: The starter is the first test of all: whether she turns, how fast, and whether she fires splits starting trouble into electrics, fuel and the engine itself.

| Answer | Still suspected |
|---|---|
| Nothing turns: a click, a clunk or nothing | none of these |
| She turns over slowly and won't fire | none of these |
| She turns over well but never fires | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs |
| She fires, then dies or runs rough and stops | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs |
| She starts and keeps running (a sound truck) | Dry tank, Worn engine, Fouled spark plugs |

Q: Watch her exhaust stack while she turns over. Any smoke?

> Why we ask: Smoke while cranking means fuel is reaching the cylinders and being squirted in, even if it doesn't catch. No smoke at all means no fuel is getting there.

| Answer | Still suspected |
|---|---|
| Puffs of white or grey smoke (a sound truck) | Dry tank, Water in the fuel filter, Worn engine, Fouled spark plugs |
| No smoke at all | Dry tank, Air in the fuel line, Water in the fuel filter |

Q: Take the filler cap off her tank and look in (don't trust the gauge on an old truck). Is there fuel?

> Why we ask: Fuel gauge senders stick on trucks that have stood. Looking in the tank is the only sure way.

| Answer | Still suspected |
|---|---|
| Fuel in the tank (a sound truck) | Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs |
| Dry, or only a splash in the bottom | Dry tank |

Q: Bonnet open: crack the bleed screw on the fuel filter's head with the torque wrench and give the hand primer a few strokes. What comes out?

> Why we ask: A diesel's injection pump can't push air. Bleeding shows whether solid fuel reaches the filter: air means it must be bled, solid fuel means the fuel side is fine to there.

| Answer | Still suspected |
|---|---|
| Solid fuel, no bubbles (a sound truck) | Dry tank, Water in the fuel filter, Worn engine, Fouled spark plugs |
| Air hisses out, or froth | Dry tank, Air in the fuel line |
| Nothing: the primer sucks nothing up | Dry tank |

Q: Bonnet open: look at the fuel filter's glass bowl. What do you see?

> Why we ask: Water is heavier than diesel and settles at the bottom of the bowl as a clear layer under the fuel. Water won't burn, so a slug of it stops her.

| Answer | Still suspected |
|---|---|
| Just clean fuel (a sound truck) | Dry tank, Air in the fuel line, Worn engine, Fouled spark plugs |
| A layer of water under the fuel | Water in the fuel filter |

Q: Screw a spark plug out with the torque wrench and look at its tip. What is it like?

> Why we ask: A plug's tip tells how its cylinder burns. Tan and dry is healthy; black, wet and oily means the spark is shorting away and the cylinder isn't firing.

| Answer | Still suspected |
|---|---|
| Tan and dry (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine |
| Black, wet and oily | Fouled spark plugs |

Q: Screw the compression tester into a cylinder in place of its plug or injector and turn her over. Do the same for each. What does the worst one read?

> Why we ask: A diesel fires on the heat of squeezed air alone. Worn rings or valves let the squeeze leak away, so she spins freely and won't fire cold, and burns oil when she runs.

| Answer | Still suspected |
|---|---|
| All about the same, near full (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Fouled spark plugs |
| Well down on one or all | Worn engine |

## She runs hot

The water gauge climbs, she steams or loses water.

| Suspect | What the part does | How to fix |
|---|---|---|
| Leaking radiator | The radiator cools her water through thin tubes. A leak in them drips water under her nose, fast once she is hot. | [[diagnose-engine]] |

Q: Look under her after she has stood, and again after a run. What is dripping?

> Why we ask: Oil is dark and slippery; coolant is thin and watery. Where it drips from, and what it is, points to the part leaking.

| Answer | Still suspected |
|---|---|
| Nothing (a sound truck) | none of these |
| Dark oil | none of these |
| Water or coolant | Leaking radiator |
| Both | Leaking radiator |

## She won't drive

The engine runs but she won't move, or drags and labours.

| Suspect | What the part does | How to fix |
|---|---|---|
| Stripped gearbox | The gearbox's toothed wheels carry the engine's turn to the wheels at a choice of speeds. Stripped teeth carry nothing. | [[diagnose-running-gear]] |
| Brakes rusted on | Each brake presses shoes against a drum turning with the wheel. Left standing wet, the shoes rust to the drum and hold the wheel. | [[diagnose-running-gear]] |
| Flat tyre | The tyre carries her weight on air. Let down, she sits on the rim's edge, drags and steers heavily. | [[diagnose-running-gear]] |
| Missing tyre | A wheel is a steel rim with a tyre on it. Without the tyre she runs on the bare rim. | [[diagnose-running-gear]] |
| Broken wheel | The steel rim holds the tyre's bead and its air. Cracked and buckled, it can't hold air at all. | [[diagnose-running-gear]] |

Q: Start her, handbrake off, put her in first and let the clutch out gently. What happens?

> Why we ask: This tests everything from the clutch to the wheels at once: whether drive gets through, and whether something is holding her back.

| Answer | Still suspected |
|---|---|
| She pulls away (a sound truck) | Flat tyre, Missing tyre, Broken wheel |
| The engine revs but she doesn't move | Stripped gearbox, Brakes rusted on |
| She moves, but drags and labours | Brakes rusted on, Flat tyre, Missing tyre, Broken wheel |
| She stalls | Brakes rusted on |

Q: Jack up each wheel in turn, handbrake off and out of gear, and spin it by hand. Do they all turn?

> Why we ask: Brake shoes that have stood wet for years rust to their drums. A wheel that won't turn by hand is held by its brake.

| Answer | Still suspected |
|---|---|
| They all spin (a sound truck) | Stripped gearbox, Flat tyre, Missing tyre, Broken wheel |
| One or more won't turn | Brakes rusted on |

Q: Sit in her and pull the handbrake lever up. Does it bite firmly after a few clicks?

> Why we ask: The handbrake works the rear brakes through a cable or linkage. When it stretches or the shoes wear, the lever comes right up and holds nothing.

| Answer | Still suspected |
|---|---|
| It bites after a few clicks (a sound truck) | Stripped gearbox, Brakes rusted on, Flat tyre, Missing tyre, Broken wheel |
| It comes right up and holds nothing | Brakes rusted on |

Q: Walk round her and look at every tyre and wheel. What is the worst you see?

> Why we ask: A soft tyre makes her sit low on that corner, drag and steer heavily. Looking first tells you whether it's air, the tyre or the wheel.

| Answer | Still suspected |
|---|---|
| All up and sound (a sound truck) | Stripped gearbox, Brakes rusted on |
| One is soft | none of these |
| One is flat | Flat tyre |
| A wheel with no tyre, on the bare rim | Missing tyre |
| A cracked, buckled rim | Broken wheel |

Q: Put the foot pump on the worst tyre, pump it up and give it a couple of minutes. Does it hold?

> Why we ask: A tyre that was just let down holds once pumped. A perished one leaks out through its cracks; a broken rim or a missing tyre won't take air at all.

| Answer | Still suspected |
|---|---|
| It holds (a sound truck) | Stripped gearbox, Brakes rusted on, Flat tyre |
| It goes soft again | none of these |
| It won't take air | Missing tyre, Broken wheel |

## She won't stay parked

The handbrake is on and she still rolls away.

| Suspect | What the part does | How to fix |
|---|---|---|
| Slack handbrake | The handbrake lever pulls the rear brake shoes on through a linkage. Stretched or worn, it comes right up and holds nothing. | [[diagnose-running-gear]] |

Q: Sit in her and pull the handbrake lever up. Does it bite firmly after a few clicks?

> Why we ask: The handbrake works the rear brakes through a cable or linkage. When it stretches or the shoes wear, the lever comes right up and holds nothing.

| Answer | Still suspected |
|---|---|
| It bites after a few clicks (a sound truck) | none of these |
| It comes right up and holds nothing | Slack handbrake |

## A tyre or wheel is wrong

She sits low on a corner, drags, or a tyre won't hold air.

| Suspect | What the part does | How to fix |
|---|---|---|
| Flat tyre | The tyre carries her weight on air. Let down, she sits on the rim's edge, drags and steers heavily. | [[diagnose-running-gear]] |
| Perished tyre | Rubber perishes with age and sun: fine cracks let the air seep out, however often it is pumped up. | [[diagnose-running-gear]] |
| Missing tyre | A wheel is a steel rim with a tyre on it. Without the tyre she runs on the bare rim. | [[diagnose-running-gear]] |
| Broken wheel | The steel rim holds the tyre's bead and its air. Cracked and buckled, it can't hold air at all. | [[diagnose-running-gear]] |

Q: Walk round her and look at every tyre and wheel. What is the worst you see?

> Why we ask: A soft tyre makes her sit low on that corner, drag and steer heavily. Looking first tells you whether it's air, the tyre or the wheel.

| Answer | Still suspected |
|---|---|
| All up and sound (a sound truck) | none of these |
| One is soft | Perished tyre |
| One is flat | Flat tyre, Perished tyre |
| A wheel with no tyre, on the bare rim | Missing tyre |
| A cracked, buckled rim | Broken wheel |

Q: Put the foot pump on the worst tyre, pump it up and give it a couple of minutes. Does it hold?

> Why we ask: A tyre that was just let down holds once pumped. A perished one leaks out through its cracks; a broken rim or a missing tyre won't take air at all.

| Answer | Still suspected |
|---|---|
| It holds (a sound truck) | Flat tyre |
| It goes soft again | Perished tyre |
| It won't take air | Missing tyre, Broken wheel |

## Oil or water on the floor

Drips or a puddle under her, or a level that keeps falling.

| Suspect | What the part does | How to fix |
|---|---|---|
| Leaking radiator | The radiator cools her water through thin tubes. A leak in them drips water under her nose, fast once she is hot. | [[diagnose-engine]] |
| Oil leak | Her engine is one piece, its oil sealed in by gaskets all round. A weep anywhere on it drips oil under her and her level falls. | [[diagnose-engine]] |
| Sump plug weeping | The sump plug lets the old oil out at an oil change. A copper washer under its head seals it; a loose plug or a flattened washer weeps. | [[diagnose-oil-leaks]] |
| Oil filter weeping | The oil filter cleans her oil as the pump pushes it round. A rubber seal on its rim seals it to the block, under pressure only while she runs. | [[diagnose-oil-leaks]] |
| Rocker cover gasket | The rocker cover keeps the oil the rockers splash about inside the top of her engine. A cork or rubber gasket seals it to the head. | [[diagnose-oil-leaks]] |
| Sump gasket | The sump is the pan under her engine that holds her oil. A gasket seals it to the block all the way round. | [[diagnose-oil-leaks]] |
| Rear crankshaft seal | The rear crankshaft seal keeps her oil in where the crankshaft comes out of the back of the engine to the flywheel and clutch. Oil past it soaks the clutch. | [[diagnose-oil-leaks]] |
| Head gasket (oil side) | The head gasket seals the head to the block: her fire, her water and her oil each in their own passages. Gone on its oil side, oil gets out at the joint and into her water. | [[diagnose-oil-leaks]] |

Q: Look under her after she has stood, and again after a run. What is dripping?

> Why we ask: Oil is dark and slippery; coolant is thin and watery. Where it drips from, and what it is, points to the part leaking.

| Answer | Still suspected |
|---|---|
| Nothing (a sound truck) | none of these |
| Dark oil | Oil leak, Sump plug weeping, Oil filter weeping, Rocker cover gasket, Sump gasket, Rear crankshaft seal, Head gasket (oil side) |
| Water or coolant | Leaking radiator |
| Both | Leaking radiator, Oil leak, Sump plug weeping, Oil filter weeping, Rocker cover gasket, Sump gasket, Rear crankshaft seal, Head gasket (oil side) |

Q: Look under her where the oil drops fall, standing and then with her running. Where do they come from?

> Why we ask: Oil runs down and drops off the lowest point it reaches. Straight under the sump plug, off the engine and sump's edges, or from the bellhousing behind the engine each point to different leaks.

| Answer | Still suspected |
|---|---|
| No oil drops (a sound truck) | Leaking radiator |
| Straight under the sump plug | Sump plug weeping |
| Off the engine or the sump's edges | Oil leak, Oil filter weeping, Rocker cover gasket, Sump gasket, Head gasket (oil side) |
| From the bellhousing, behind the engine | Rear crankshaft seal |

Q: Clean her engine with the degreaser (or wipe the wet parts with a rag), run her a minute or two, then look. What is the highest part that is wet with fresh, shiny oil?

> Why we ask: Oil only runs down, so the top of the fresh oil is where it comes out. Cleaning first takes away the old grime and runs from before, so only the leak's own oil shows.

| Answer | Still suspected |
|---|---|
| Nothing goes wet (a sound truck) | Leaking radiator, Oil leak |
| The rocker cover's edge, on top | Rocker cover gasket |
| The joint between head and block | Head gasket (oil side) |
| The oil filter | Oil filter weeping |
| The sump: its joint with the block, or its plug | Sump plug weeping, Sump gasket |
| Nothing on the engine: the bottom of the bellhousing | Rear crankshaft seal |

Q: With her cold, take the radiator cap off and look in the neck. What is there?

> Why we ask: Her water and her oil are kept apart by the head gasket. Where it has gone between them, oil gets into the water and churns into brown sludge under the cap.

| Answer | Still suspected |
|---|---|
| Clean water (a sound truck) | Leaking radiator, Oil leak, Sump plug weeping, Oil filter weeping, Rocker cover gasket, Sump gasket, Rear crankshaft seal |
| Brown sludge, murky water | Head gasket (oil side) |

## Her batteries keep going flat

She was fine yesterday and today the batteries are down.

| Suspect | What the part does | How to fix |
|---|---|---|
| Flat batteries | The two 12 V batteries store the charge that turns the starter and lights the lamps. Old ones lose the strength to hold it. | [[diagnose-electrics]] |
| Damp starter | The starter and dynamo sit low on the engine. After a ford they stay wet, and current leaks away across them. | [[diagnose-electrics]] |

Q: Get in, master switch on, and press the starter. What does she do?

> Why we ask: The starter is the first test of all: whether she turns, how fast, and whether she fires splits starting trouble into electrics, fuel and the engine itself.

| Answer | Still suspected |
|---|---|
| Nothing turns: a click, a clunk or nothing | Flat batteries, Damp starter |
| She turns over slowly and won't fire | Flat batteries, Damp starter |
| She turns over well but never fires | Damp starter |
| She fires, then dies or runs rough and stops | none of these |
| She starts and keeps running (a sound truck) | Damp starter |

Q: Open the battery locker and put the multimeter on her terminals. What does it read?

> Why we ask: Two 12 V batteries in series make 24 V. A sound pair reads a little over 24 V at rest; under it they can't turn a big diesel.

| Answer | Still suspected |
|---|---|
| 24 V or more (a sound truck) | Damp starter |
| Under 24 V | Flat batteries, Damp starter |

Q: Keep the meter on her batteries while a mate presses the starter. What do the volts do?

> Why we ask: A tired battery can read fine at rest and collapse the moment the starter pulls 500 amps from it. Good batteries dip a little and hold.

| Answer | Still suspected |
|---|---|
| They dip a little and hold (a sound truck) | Damp starter |
| They collapse towards nothing | Flat batteries, Damp starter |

Q: Bonnet open: look at her starter motor and dynamo. Dry, or beads of water?

> Why we ask: After a ford, water on the starter and dynamo lets current leak away: the starter turns weakly and the batteries run down overnight.

| Answer | Still suspected |
|---|---|
| Dry (a sound truck) | Flat batteries |
| Beads of water on them | Damp starter |

## Her lamps are wrong

A headlamp is dark, both are, or they are dim and yellow.

| Suspect | What the part does | How to fix |
|---|---|---|
| blownFuse | Each lamp circuit runs through a glass fuse in the fuse box on her left inner wing; it blows to save the wiring. |  |
| deadBulb | Each headlamp's bulb sits in the lamp, its filament lit by her volts. |  |
| badEarth | The earth strap is the way home for every current to her batteries. |  |

Q: Switch her master and her lamps on, engine off, and look at the headlamps.

> Why we ask: A lamp needs its fuse, its bulb and a good earth: which lamps are out, and how bright the rest are, says which.

| Answer | Still suspected |
|---|---|
| Both bright (a sound truck) | none of these |
| Both lit but dim and yellow | badEarth |
| One lit, one dark | deadBulb |
| Both dark | blownFuse |

Q: Start her, pull the hand throttle out a little, and put the multimeter on her battery terminals.

> Why we ask: Running, the dynamo should lift her volts to its charging volts; at rest the meter only shows what the batteries hold.

| Answer | Still suspected |
|---|---|
| Up at her charging volts (a sound truck) | blownFuse, deadBulb, badEarth |
| Up a little, not all the way | badEarth |
| No higher than at rest | none of these |
| Well over her charging volts | none of these |

Q: Look at the earth strap from the back of her engine to her frame.

> Why we ask: Every current goes home through her frame; the engine's way there is one braided strap, and a corroded one starves everything.

| Answer | Still suspected |
|---|---|
| Clean and tight (a sound truck) | blownFuse, deadBulb |
| Green, frayed or eaten through | badEarth |

## Her batteries don't charge

Running, the meter shows no charge, or too much and the batteries boil.

| Suspect | What the part does | How to fix |
|---|---|---|
| badEarth | The earth strap is the way home for every current to her batteries. |  |
| wornDynamo | The dynamo, belted to her engine, makes the current that charges her batteries running. |  |
| deadRegulator | The control box (regulator) passes the dynamo's charge to the batteries and holds the volts steady. |  |
| overcharging | The control box's points cut the charge back once the batteries are full; stuck shut, they never do. |  |

Q: Switch her master and her lamps on, engine off, and look at the headlamps.

> Why we ask: A lamp needs its fuse, its bulb and a good earth: which lamps are out, and how bright the rest are, says which.

| Answer | Still suspected |
|---|---|
| Both bright (a sound truck) | wornDynamo, deadRegulator, overcharging |
| Both lit but dim and yellow | badEarth |
| One lit, one dark | none of these |
| Both dark | none of these |

Q: Start her, pull the hand throttle out a little, and put the multimeter on her battery terminals.

> Why we ask: Running, the dynamo should lift her volts to its charging volts; at rest the meter only shows what the batteries hold.

| Answer | Still suspected |
|---|---|
| Up at her charging volts (a sound truck) | badEarth |
| Up a little, not all the way | badEarth |
| No higher than at rest | wornDynamo, deadRegulator |
| Well over her charging volts | overcharging |

Q: Running, put the multimeter on the dynamo's own output terminal and her frame.

> Why we ask: If the dynamo makes its volts there, the dynamo is good and the fault is between it and the batteries: the control box.

| Answer | Still suspected |
|---|---|
| It makes its volts (a sound truck) | badEarth, deadRegulator, overcharging |
| Nothing | wornDynamo |

Q: Look at the earth strap from the back of her engine to her frame.

> Why we ask: Every current goes home through her frame; the engine's way there is one braided strap, and a corroded one starves everything.

| Answer | Still suspected |
|---|---|
| Clean and tight (a sound truck) | wornDynamo, deadRegulator, overcharging |
| Green, frayed or eaten through | badEarth |

## Her clutch, gears or drive are wrong

She slips, lurches off and stalls, jumps out of gear, or the engine pulls and the wheels don't.

| Suspect | What the part does | How to fix |
|---|---|---|
| stuckClutch | The clutch plate, pressed between flywheel and pressure plate, joins the engine to the gearbox. |  |
| slippingClutch | The clutch plate's linings grip the flywheel; worn thin, they slip under load. |  |
| wornSynchro | The gearbox's synchromesh matches speeds as a gear goes in and helps hold it there. |  |
| brokenHalfShaft | A half shaft takes the drive from the differential out to each rear wheel. |  |

Q: Running, handbrake on and your foot on the brake, put her in first with the clutch down. Does she stay running?

> Why we ask: With the pedal down the clutch should part the engine from the gearbox; a plate rusted to the flywheel can't let go.

| Answer | Still suspected |
|---|---|
| She idles on (a sound truck) | slippingClutch, wornSynchro, brokenHalfShaft |
| She lurches and stalls | stuckClutch |

Q: The stall test: running, both brakes hard on, top gear, clutch up and the throttle down for a few seconds.

> Why we ask: A sound clutch can't slip against the brakes, so it pulls the revs right down or stalls her; a worn one lets the engine race.

| Answer | Still suspected |
|---|---|
| The revs are pulled down (a sound truck) | stuckClutch, wornSynchro, brokenHalfShaft |
| The revs rise and she doesn't stall | slippingClutch, brokenHalfShaft |

Q: Drive her up through second into third, then lift right off the throttle. Does she stay in gear?

> Why we ask: The synchromesh cones and the gears' dogs hold her in gear on the overrun; worn, they push the gear back out.

| Answer | Still suspected |
|---|---|
| She stays in gear (a sound truck) | stuckClutch, slippingClutch, brokenHalfShaft |
| She jumps out of gear | wornSynchro, brokenHalfShaft |

Q: Jack her rear wheels clear, start her and put her in first. Do the rear wheels turn?

> Why we ask: The propeller shaft drives the axle's differential, and a half shaft each side takes it to the wheel; a snapped one turns nothing, and on an open diff neither wheel gets drive.

| Answer | Still suspected |
|---|---|
| They turn (a sound truck) | stuckClutch, slippingClutch, wornSynchro |
| They stay still | brokenHalfShaft |

## A noise from underneath

A squeal, whine, rumble or clunk from under her as she runs or drives.

| Suspect | What the part does | How to fix |
|---|---|---|
| wornReleaseBearing | The release bearing pushes on the clutch's fingers when the pedal goes down. |  |
| lowGearboxOil | The gearbox's gears run in gear oil up to its level plug. |  |
| lowAxleOil | The rear axle's crown wheel and pinion run in gear oil up to its filler plug. |  |
| wornJoint | A universal joint at each end of a propeller shaft lets it bend as her axle moves. |  |
| rumblingBearing | Each wheel turns on its hub's bearings. |  |
| wornShackle | A shackle hangs each spring's back eye from her frame and lets the spring flex. |  |

Q: Running at a standstill, listen at the bellhousing with the clutch in and out.

> Why we ask: The release bearing turns against the clutch's springs; worn, it squeals or rumbles while it presses.

| Answer | Still suspected |
|---|---|
| Quiet (a sound truck) | lowGearboxOil, lowAxleOil, wornJoint, rumblingBearing, wornShackle |
| A squeal or rumble | wornReleaseBearing |

Q: Take out the gearbox's level plug with a spanner. Does oil come to the hole?

> Why we ask: A gearbox full to its level plug runs quiet; low, its gears and bearings whine and wear.

| Answer | Still suspected |
|---|---|
| Up to the plug (a sound truck) | wornReleaseBearing, lowAxleOil, wornJoint, rumblingBearing, wornShackle |
| Low: nothing at the hole | lowGearboxOil |

Q: Take out each rear axle's filler plug. Does oil come to the hole?

> Why we ask: The axle's crown wheel and pinion run in gear oil; low, they whine, worst off the throttle.

| Answer | Still suspected |
|---|---|
| Up to the plug (a sound truck) | wornReleaseBearing, lowGearboxOil, wornJoint, rumblingBearing, wornShackle |
| Low | lowAxleOil |

Q: Under her, twist each propeller shaft by hand against its axle.

> Why we ask: A universal joint lets the shaft bend as her axle moves; worn, it has slack that clunks as the drive takes up.

| Answer | Still suspected |
|---|---|
| No slack (a sound truck) | wornReleaseBearing, lowGearboxOil, lowAxleOil, rumblingBearing, wornShackle |
| Slack that clunks | wornJoint |

Q: Jack each wheel clear and rock it top and bottom.

> Why we ask: Her wheel turns on bearings in its hub; worn, they rumble with road speed, run hot and let the wheel rock.

| Answer | Still suspected |
|---|---|
| No movement (a sound truck) | wornReleaseBearing, lowGearboxOil, lowAxleOil, wornJoint, wornShackle |
| One rocks on its hub | rumblingBearing |

Q: Jack her frame and watch each spring's back eye and its shackle.

> Why we ask: The shackle lets the spring grow longer as it flattens; worn pins clunk over every bump.

| Answer | Still suspected |
|---|---|
| Tight (a sound truck) | wornReleaseBearing, lowGearboxOil, lowAxleOil, wornJoint, rumblingBearing |
| A shackle moves on its pins | wornShackle |

## Her brakes are wrong

Weak, spongy or sinking brakes, one that drags or pulls, or oil inside a wheel.

| Suspect | What the part does | How to fix |
|---|---|---|
| wornShoes | Brake shoes push their linings out against the drum to stop the wheel. |  |
| seizedShoe | Each shoe pivots at its foot so the springs can pull it off the drum. |  |
| oilyShoes | The linings grip only dry; oil on them makes them slide. |  |
| brakeFluidLeak | A flexible rubber hose takes the brake fluid to each wheel's cylinder as the axle moves. |  |
| airInBrakes | The master cylinder pushes fluid down the pipes to each brake; fluid doesn't squash, air does. |  |
| leakingAxleSeal | An oil seal at the end of each half shaft keeps the axle's oil in. |  |

Q: Look at the brake fluid in the master cylinder's see-through reservoir.

> Why we ask: The brakes are pushed by fluid; the reservoir drops only when it leaks out somewhere.

| Answer | Still suspected |
|---|---|
| Up to the line (a sound truck) | wornShoes, seizedShoe, oilyShoes, airInBrakes, leakingAxleSeal |
| Below it | brakeFluidLeak |

Q: Sitting in the cab, push the brake pedal hard.

> Why we ask: Fluid doesn't squash, so the pedal should stop firm; air squashes and makes it spongy, and with too little fluid it goes towards the floor.

| Answer | Still suspected |
|---|---|
| Firm, high up (a sound truck) | wornShoes, seizedShoe, oilyShoes, brakeFluidLeak, leakingAxleSeal |
| Spongy | airInBrakes |
| It sinks towards the floor | none of these |

Q: Take a wheel and its brake drum off at each corner and look at the shoes.

> Why we ask: The shoes' linings rub on the drum to stop her; worn thin they grind and barely bite, and oil on them makes them slide.

| Answer | Still suspected |
|---|---|
| Good thick linings (a sound truck) | seizedShoe, brakeFluidLeak, airInBrakes, leakingAxleSeal |
| Worn to the rivets | wornShoes |
| Soaked in oil | oilyShoes, leakingAxleSeal |

Q: Jack each wheel clear, out of gear and the handbrake off, and turn it by hand.

> Why we ask: A brake should let go when the pedal does; a shoe seized on its pivot drags all the time, heats its drum and pulls her to that side.

| Answer | Still suspected |
|---|---|
| They all turn freely (a sound truck) | wornShoes, oilyShoes, brakeFluidLeak, airInBrakes, leakingAxleSeal |
| One drags | seizedShoe |

Q: Shine a torch on the inside of each rear wheel, at the brake's backplate.

> Why we ask: The half shaft's oil seal keeps the axle's oil in; past it, gear oil runs down the backplate, drips, and in time soaks that wheel's brake.

| Answer | Still suspected |
|---|---|
| Dry (a sound truck) | wornShoes, seizedShoe, oilyShoes, brakeFluidLeak, airInBrakes |
| Wet with oil | leakingAxleSeal |

## Her steering or springs are wrong

Play in the steering wheel, she wanders or knocks, a corner sits low, or she bounces on.

| Suspect | What the part does | How to fix |
|---|---|---|
| wornShackle | A shackle hangs each spring's back eye from her frame and lets the spring flex. |  |
| wornTrackRodEnd | The track rod ties the two front wheels to steer together, a ball joint each end. |  |
| wornSteeringBox | The steering box turns the steering wheel's turns into the drop arm's swing. |  |
| brokenLeaf | Each leaf spring is a stack of steel leaves that carries her corner. |  |
| leakingDamper | A telescopic damper at each wheel stops the spring bouncing. |  |

Q: Jack her frame and watch each spring's back eye and its shackle.

> Why we ask: The shackle lets the spring grow longer as it flattens; worn pins clunk over every bump.

| Answer | Still suspected |
|---|---|
| Tight (a sound truck) | wornTrackRodEnd, wornSteeringBox, brokenLeaf, leakingDamper |
| A shackle moves on its pins | wornShackle |

Q: Her wheels on the ground, rock the steering wheel to and fro. How far before the road wheels move?

> Why we ask: The steering wheel turns the box, the box the drop arm, the drag link and track rod the wheels; every worn joint adds slack.

| Answer | Still suspected |
|---|---|
| They move almost at once (a sound truck) | wornShackle, brokenLeaf, leakingDamper |
| A lot of slack first | wornTrackRodEnd, wornSteeringBox |

Q: Get a mate to rock the steering wheel while you watch the track rod ends.

> Why we ask: Each track rod end is a ball joint; worn, the rod moves before the wheel does, and it knocks.

| Answer | Still suspected |
|---|---|
| They move together (a sound truck) | wornShackle, wornSteeringBox, brokenLeaf, leakingDamper |
| One knocks and moves first | wornTrackRodEnd |

Q: Get a mate to rock the steering wheel while you watch the steering box's drop arm.

> Why we ask: If the drop arm lags the steering wheel, the slack is inside the box.

| Answer | Still suspected |
|---|---|
| It follows at once (a sound truck) | wornShackle, wornTrackRodEnd, brokenLeaf, leakingDamper |
| It lags | wornSteeringBox |

Q: On the flat, measure from the ground to each wheel arch with a tape.

> Why we ask: Her springs hold each corner up the same; a broken leaf lets its corner sit low.

| Answer | Still suspected |
|---|---|
| All the same (a sound truck) | wornShackle, wornTrackRodEnd, wornSteeringBox, leakingDamper |
| One corner low | brokenLeaf |

Q: Push each corner down hard and let go.

> Why we ask: A damper stops the spring bouncing on; leaked out, the corner bounces two or three times.

| Answer | Still suspected |
|---|---|
| It settles at once (a sound truck) | wornShackle, wornTrackRodEnd, wornSteeringBox, brokenLeaf |
| One bounces on | leakingDamper |

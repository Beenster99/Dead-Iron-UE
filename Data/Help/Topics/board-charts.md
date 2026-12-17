---
id: board-charts
title: The board's charts
section: Diagnosing faults
order: 4
keywords: board, fault-finding, chart, charts, whiteboard, job card, why we ask
---
Every chart on the fault-finding board ([[board]]), whole: for each thing it can do, the suspects, what each part does, and every question the board can ask, with why we ask it and what each answer leaves suspected. The board asks them one at a time, best first. This page is printed from the board's own charts, so the two always agree.

## It won't start

It won't turn over, or turns over and won't fire, or fires and dies.

| Suspect | What the part does | How to fix |
|---|---|---|
| Flat batteries | The two 12 V batteries store the charge that turns the starter and lights the lamps. Old ones lose the strength to hold it. | [[diagnose-electrics]] |
| Seized starter | The starter motor throws a small gear into the flywheel's teeth and turns the engine until it fires. Rusted solid, it clunks and turns nothing. | [[diagnose-electrics]] |
| Worn starter | The starter motor's carbon brushes carry current to its spinning armature. Worn short, it turns the engine too slowly to fire. | [[diagnose-electrics]] |
| Damp starter | The starter and dynamo sit low on the engine. After a ford they stay wet, and current leaks away across them. | [[diagnose-electrics]] |
| Dry tank | The tank holds its fuel. A dry tank lets air into the line behind the last of it. | [[diagnose-fuel]] |
| Air in the fuel line (diesels only) | The lift pump draws fuel from the tank through the filter to the injection pump. A diesel's injection pump can't push air, so one bubble in the line stops it. | [[diagnose-fuel]] |
| Water in the fuel filter | The fuel filter's glass bowl catches water and dirt before they reach the injection pump. Water collects at the bottom until it is drained. | [[diagnose-fuel]] |
| Seized stop lever | The stop lever on the injection pump shuts the fuel off when the cab's stop knob is pulled. Rusted at stop, it never lets fuel through. | [[diagnose-fuel]] |
| Worn engine | Piston rings and valves seal each cylinder so the air can be squeezed hot enough to light the fuel. Worn, the squeeze leaks away. | [[diagnose-engine]] |
| Seized engine | The crankshaft turns in its bearings on a film of oil. Run dry or rusted after years, the engine seizes solid. | [[diagnose-engine]] |
| Drowned engine | The air intake feeds the cylinders. Below the water line it drinks water instead, and water can't be squeezed: the engine locks. | [[diagnose-engine]] |
| Fouled spark plugs | Each spark plug makes the spark that lights the petrol in its cylinder. Coated in oil and soot, the spark shorts away instead of jumping the gap. | [[diagnose-electrics]] |
| Burnt-out glow plugs | Glow plugs heat each cylinder before a cold start, so the first squeeze is hot enough to light the diesel. | [[diagnose-electrics]] |
| deadCoil | The ignition coil turns its battery's volts into the thousands that jump the plug gaps. Dead, there's no spark anywhere. |  |
| crackedRotor | The rotor arm spins inside the distributor cap, handing the coil's spark to each plug lead in turn. Cracked, the spark goes to earth. |  |
| crackedCap | The distributor cap holds a post for each plug lead round the rotor. A crack lets the spark track across it to the wrong place. |  |
| dirtyPoints | The contact points open and close to switch the coil, once for each spark. Burnt and pitted, the spark goes weak. |  |
| failedCondenser | The condenser takes the spark that would jump across the opening points. Failed, the spark is weak and the points burn. |  |
| timingOut | The distributor's position on the engine sets when each spark comes. Turned late, it's hard to start, gutless and runs hot. |  |
| gummedCarb | The carburettor mixes petrol with its air through tiny jets. Left with old petrol, it varnishes up and passes none. |  |
| stuckFloat | The carburettor's float shuts the petrol off when the bowl is full. Stuck, it floods it. |  |
| perishedFuelLine | The fuel line runs from its tank to its lift pump. Perished, it draws air: it runs, then dies. |  |
| failedInjectionPump | The injection pump meters and squirts fuel to each injector at high pressure. Failed, fuel reaches it but none comes out: it cranks and never fires. |  |
| deadTankPump | The fuel pump lifts fuel from the tank to the engine. Dead, nothing comes: it cranks well and never fires. |  |

Q: Get in, master switch on, and press the starter. What does it do?

> Why we ask: The starter is the first test of all: whether it turns, how fast, and whether it fires splits starting trouble into electrics, fuel and the engine itself.

| Answer | Still suspected |
|---|---|
| Nothing turns: a click, a clunk or nothing | Flat batteries, Seized starter, Damp starter, Seized engine, Drowned engine |
| It turns over slowly and won't fire | Flat batteries, Worn starter, Damp starter |
| It turns over well but never fires | Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, dirtyPoints, timingOut, perishedFuelLine, failedInjectionPump, deadTankPump |
| It fires, then dies or runs rough and stops | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, Burnt-out glow plugs, crackedCap, gummedCarb |
| It starts and keeps running (a sound truck) | Damp starter, Dry tank, Worn engine, Fouled spark plugs, Burnt-out glow plugs, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine |

Q: Open the battery locker and put the multimeter on its terminals. What does it read?

> Why we ask: Two 12 V batteries in series make 24 V. A sound pair reads a little over 24 V at rest; under it they can't turn a big diesel.

| Answer | Still suspected |
|---|---|
| 24 V or more (a sound truck) | Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| Under 24 V | Flat batteries, Damp starter |

Q: Keep the multimeter on its battery terminals and press the starter for a few seconds. What do the volts do?

> Why we ask: A tired battery can read fine at rest and collapse the moment the starter pulls 500 amps from it. Good batteries dip a little and hold.

| Answer | Still suspected |
|---|---|
| They dip a little and hold (a sound truck) | Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| They collapse towards nothing | Flat batteries, Damp starter |

Q: Watch its exhaust stack while it turns over. Any smoke?

> Why we ask: Smoke while cranking means fuel is reaching the cylinders and being squirted in, even if it doesn't catch. No smoke at all means no fuel is getting there.

| Answer | Still suspected |
|---|---|
| Puffs of white or grey smoke (a sound truck) | Flat batteries, Worn starter, Damp starter, Dry tank, Water in the fuel filter, Worn engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine |
| No smoke at all | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Seized engine, Drowned engine, perishedFuelLine, failedInjectionPump, deadTankPump |

Q: Take the filler cap off its tank and look in (don't trust the gauge on an old truck). Is there fuel?

> Why we ask: Fuel gauge senders stick on trucks that have stood. Looking in the tank is the only sure way.

| Answer | Still suspected |
|---|---|
| Fuel in the tank (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| Dry, or only a splash in the bottom | Dry tank |

Q: Bonnet open: crack the bleed screw on the fuel filter's head with the torque wrench and give the hand primer a few strokes. What comes out?

> Why we ask: A diesel's injection pump can't push air. Bleeding shows whether solid fuel reaches the filter: air means it must be bled, solid fuel means the fuel side is fine to there.

| Answer | Still suspected |
|---|---|
| Solid fuel, no bubbles (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, failedInjectionPump |
| Air hisses out, or froth | Dry tank, Air in the fuel line, perishedFuelLine, deadTankPump |
| Nothing: the primer sucks nothing up | Dry tank |

Q: Bonnet open: look at the fuel filter's glass bowl. What do you see?

> Why we ask: Water is heavier than diesel and settles at the bottom of the bowl as a clear layer under the fuel. Water won't burn, so a slug of it stops it.

| Answer | Still suspected |
|---|---|
| Just clean fuel (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| A layer of water under the fuel | Water in the fuel filter |

Q: Bonnet open: put your hand on the stop lever on the side of the injection pump and work it. Does it move freely?

> Why we ask: The stop knob pulls a lever on the pump that shuts the fuel off. On a truck that has stood for years the lever can rust solid at stop, so no fuel is ever injected.

| Answer | Still suspected |
|---|---|
| The lever follows the knob (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| The lever doesn't budge | Seized stop lever |

Q: Bonnet open: look at its starter motor and dynamo. Dry, or beads of water on them?

> Why we ask: After a ford, water on the starter and dynamo lets current leak away: the starter turns weakly and the batteries run down overnight.

| Answer | Still suspected |
|---|---|
| Dry (a sound truck) | Flat batteries, Seized starter, Worn starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| Beads of water on them | Damp starter |

Q: Put the torque wrench on the crank pulley's nut (at the bottom of the fan belt) and try to turn the engine by hand. Does it go round?

> Why we ask: This takes the starter out of it. If the engine turns by hand, the trouble is in the starter; if it won't budge, the engine itself is locked.

| Answer | Still suspected |
|---|---|
| It turns, stiffly but steadily (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| It won't budge | Seized engine, Drowned engine |

Q: Take one spark plug or injector out with the torque wrench, then press the starter for a few seconds and watch the hole. Does anything spurt out?

> Why we ask: Water can't be squashed. Drawn in through the air intake in deep water, it fills the cylinders and locks the engine. Opened up, the water has somewhere to go.

| Answer | Still suspected |
|---|---|
| Nothing but air or fuel (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| Water spurts out | Drowned engine |

Q: Screw a spark plug out with the torque wrench and look at its tip. What is it like?

> Why we ask: A plug's tip tells how its cylinder burns. Tan and dry is healthy; black, wet and oily means the spark is shorting away and the cylinder isn't firing.

| Answer | Still suspected |
|---|---|
| Tan and dry (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| Black, wet and oily | Fouled spark plugs |

Q: Bonnet open: put the multimeter on each glow plug in turn. Do they all show a reading?

> Why we ask: A glow plug is a little heater in each cylinder for cold starts. A burnt-out one is an open circuit: the meter reads nothing across it.

| Answer | Still suspected |
|---|---|
| Every one reads (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| Some or all read nothing | Burnt-out glow plugs |

Q: Screw the compression tester into a cylinder in place of its plug or injector and press the starter. Do the same for each. What does the worst one read?

> Why we ask: A diesel fires on the heat of squeezed air alone. Worn rings or valves let the squeeze leak away, so it spins freely and won't fire cold, and burns oil when it runs.

| Answer | Still suspected |
|---|---|
| All about the same, near full (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| Well down on one or all | Worn engine |

Q: Start it, handbrake off, put it in first and drive off gently. What happens?

> Why we ask: This tests everything from the clutch to the wheels at once: whether drive gets through, and whether something is holding it back.

| Answer | Still suspected |
|---|---|
| It pulls away (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| The engine revs but it doesn't move | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |
| It moves, but drags and labours | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |
| It stalls | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, gummedCarb |

Q: Shine the torch on its sump, gearbox and axles, after it has stood and again after a run. What is dripping?

> Why we ask: Oil is dark and slippery; coolant is thin and watery. Where it drips from, and what it is, points to the part leaking.

| Answer | Still suspected |
|---|---|
| Nothing (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| Dark oil | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |
| Water or coolant | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |
| Both | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs |

Q: Bonnet open, batteries good and its engine hot: put the spark tester on the coil's own (king) lead. What spark does it show?

> Why we ask: The coil turns 12 volts into the thousands that jump a plug's gap. A fat blue crack means the coil, points and condenser are working; a thin yellow thread or nothing points at them.

| Answer | Still suspected |
|---|---|
| A fat blue crack (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, crackedRotor, crackedCap, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| A thin yellow thread | dirtyPoints, failedCondenser |
| Nothing | deadCoil, dirtyPoints |

Q: Unclip the distributor cap and lift it off. Look inside the cap and at the rotor arm. What do you see?

> Why we ask: The rotor arm carries the coil's spark round to each plug lead's post in the cap. A crack in either lets the spark track to earth before it reaches a plug.

| Answer | Still suspected |
|---|---|
| Both clean and whole (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| A fine crack in the cap, with a black track along it | crackedCap |
| The rotor arm is cracked through | crackedRotor |

Q: Cap and rotor off: turn it until the points open fully and slide the feeler gauges into the gap. What do you find?

> Why we ask: The points switch the coil on and off to make each spark. Burnt and pitted, the gap closes up and the spark goes weak.

| Answer | Still suspected |
|---|---|
| About fifteen thou, clean faces (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| The gap closed up, the faces burnt and pitted | dirtyPoints |

Q: Take the condenser off the distributor and put the multimeter across it. What does it read?

> Why we ask: The condenser soaks up the spark that would jump across the points as they open. A failed one shorts or opens: a weak spark, and the points burn.

| Answer | Still suspected |
|---|---|
| A flick, then open (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| Dead short, or nothing at all | failedCondenser |

Q: Start it, clip the timing light on the first plug lead and shine it on the crank pulley's marks. Where is the mark?

> Why we ask: The spark must come just before the piston reaches the top. Late, it is hard to start, gutless and runs hot; the timing light freezes the mark so you can see.

| Answer | Still suspected |
|---|---|
| On the pointer (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump, deadTankPump |
| Well past it: late | timingOut |

Q: Take the carburettor's top off and look at the float, the main jet and the bowl. What do you find?

> Why we ask: The carburettor mixes the petrol with its air. Old petrol leaves varnish that gums it up, a speck blocks the main jet, and a stuck float floods it.

| Answer | Still suspected |
|---|---|
| Clean and free (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, perishedFuelLine, failedInjectionPump, deadTankPump |
| Varnished up with old petrol | gummedCarb |
| The main jet blocked | none of these |
| The float stuck down, the bowl brimming | stuckFloat |

Q: With fuel in its tank, put the torque wrench on the fuel pipe's nut at the filter (a petrol engine: at the carburettor) to crack it. How does the fuel come?

> Why we ask: The lift pump draws fuel from the tank through the gauze and the line. A strong flow means all of that is good; a dribble or froth points along it.

| Answer | Still suspected |
|---|---|
| A strong, steady flow (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, failedInjectionPump |
| Only a dribble | none of these |
| Frothy, full of air | perishedFuelLine |
| Nothing | deadTankPump |

Q: Undo its fuel line at both ends and look along it in your hand. What's it like?

> Why we ask: The fuel line runs from its tank to its lift pump, under it. Crushed flat by a jack or a rock, it starves it at load; perished, it lets air in.

| Answer | Still suspected |
|---|---|
| Round, supple and whole (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, failedInjectionPump, deadTankPump |
| Squashed flat in one place | none of these |
| Cracked and perished | perishedFuelLine |

Q: Bled, with the stop pushed in: put the torque wrench on one injector's pipe union to crack it, and have it cranked. What comes out?

> Why we ask: The injection pump takes the fuel the lift pump brings and squirts it at high pressure to each injector in turn. Fuel at the filter but none at the unions means the pump itself has failed.

| Answer | Still suspected |
|---|---|
| A spurt of fuel with every turn (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, deadTankPump |
| Nothing at all | failedInjectionPump |

Q: Ignition on, put the listening rod on its fuel pump and crank it. Do you hear it pumping?

> Why we ask: The fuel pump lifts fuel from its tank to the carburettor or the filter. An electric one ticks fast as it fills, then slows; a mechanical one clicks with the cam. Dead, it is silent and nothing comes.

| Answer | Still suspected |
|---|---|
| A steady tick as it pumps (a sound truck) | Flat batteries, Seized starter, Worn starter, Damp starter, Dry tank, Air in the fuel line, Water in the fuel filter, Seized stop lever, Worn engine, Seized engine, Drowned engine, Fouled spark plugs, Burnt-out glow plugs, deadCoil, crackedRotor, crackedCap, dirtyPoints, failedCondenser, timingOut, gummedCarb, stuckFloat, perishedFuelLine, failedInjectionPump |
| Nothing at all | deadTankPump |

## It runs badly

It starts but misfires, smokes, lacks power or dies.

| Suspect | What the part does | How to fix |
|---|---|---|
| Dry tank | The tank holds its fuel. A dry tank lets air into the line behind the last of it. | [[diagnose-fuel]] |
| Air in the fuel line (diesels only) | The lift pump draws fuel from the tank through the filter to the injection pump. A diesel's injection pump can't push air, so one bubble in the line stops it. | [[diagnose-fuel]] |
| Water in the fuel filter | The fuel filter's glass bowl catches water and dirt before they reach the injection pump. Water collects at the bottom until it is drained. | [[diagnose-fuel]] |
| Worn engine | Piston rings and valves seal each cylinder so the air can be squeezed hot enough to light the fuel. Worn, the squeeze leaks away. | [[diagnose-engine]] |
| Fouled spark plugs | Each spark plug makes the spark that lights the petrol in its cylinder. Coated in oil and soot, the spark shorts away instead of jumping the gap. | [[diagnose-electrics]] |
| crackedCap | The distributor cap holds a post for each plug lead round the rotor. A crack lets the spark track across it to the wrong place. |  |
| dirtyPoints | The contact points open and close to switch the coil, once for each spark. Burnt and pitted, the spark goes weak. |  |
| failedCondenser | The condenser takes the spark that would jump across the opening points. Failed, the spark is weak and the points burn. |  |
| timingOut | The distributor's position on the engine sets when each spark comes. Turned late, it's hard to start, gutless and runs hot. |  |
| blockedJet | The carburettor's main jet meters the petrol at speed. A speck in it starves it at load. |  |
| stuckFloat | The carburettor's float shuts the petrol off when the bowl is full. Stuck, it floods it. |  |
| badLead | Each plug lead carries the spark from the cap to one plug. Perished, it sparks to earth and that cylinder never fires. |  |
| weakCoil | The ignition coil's windings are insulated from each other. An old one breaks down as it warms: the spark fades and it cuts out hot. |  |
| cloggedAirFilter | The air filter cleans every breath it takes. Choked with dust, it can't get the air to burn its fuel. |  |
| splitIntakeHose | The intake hose carries the filtered air into its engine. Split, dirty air gets in past the filter. |  |
| weakLiftPump | The lift pump draws fuel from its tank to the engine. Weak, it can't keep up at full load and it splutters. |  |
| blockedGauze | The gauze in its tank's outlet keeps rust and muck out of its fuel system. Blocked, it starves it. |  |
| perishedFuelLine | The fuel line runs from its tank to its lift pump. Perished, it draws air: it runs, then dies. |  |
| dribblingInjector | Each injector sprays a fine mist of diesel into its cylinder. One that dribbles makes that cylinder miss and smoke. |  |
| burntValve | Each cylinder's exhaust valve seals it on the squeeze. Burnt, it leaks and the cylinder misses. |  |
| stickingValve | Its valves slide in guides in the head. One sticking taps from the top and misses cold. |  |
| blownHeadGasket | The head gasket seals the head to the block, between the cylinders and round the water passages. Blown, two cylinders lose their squeeze and gas gets in its water. |  |
| crushedFuelLine | The fuel line runs under it from the tank to the lift pump. Crushed flat, fuel squeezes past but not enough at load. |  |
| blockedFinalFilter | The final fuel filter cleans its fuel before the injection pump. Choked, too little gets past and it dies when worked. |  |
| splitDiaphragm | The carburettor's piston rides on a rubber diaphragm and rises with its revs. Split, it stays down: fine at tick-over, no power opened up. |  |
| wornCamFollowers | The cam followers ride on the camshaft and push the valves open. Worn, every valve lifts short: a clatter from the top and little power revved. |  |

Q: Get in, master switch on, and press the starter. What does it do?

> Why we ask: The starter is the first test of all: whether it turns, how fast, and whether it fires splits starting trouble into electrics, fuel and the engine itself.

| Answer | Still suspected |
|---|---|
| Nothing turns: a click, a clunk or nothing | none of these |
| It turns over slowly and won't fire | none of these |
| It turns over well but never fires | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, dirtyPoints, timingOut, perishedFuelLine |
| It fires, then dies or runs rough and stops | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, blownHeadGasket |
| It starts and keeps running (a sound truck) | Dry tank, Worn engine, Fouled spark plugs, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |

Q: Watch its exhaust stack while it turns over. Any smoke?

> Why we ask: Smoke while cranking means fuel is reaching the cylinders and being squirted in, even if it doesn't catch. No smoke at all means no fuel is getting there.

| Answer | Still suspected |
|---|---|
| Puffs of white or grey smoke (a sound truck) | Dry tank, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| No smoke at all | Dry tank, Air in the fuel line, Water in the fuel filter, perishedFuelLine |

Q: Take the filler cap off its tank and look in (don't trust the gauge on an old truck). Is there fuel?

> Why we ask: Fuel gauge senders stick on trucks that have stood. Looking in the tank is the only sure way.

| Answer | Still suspected |
|---|---|
| Fuel in the tank (a sound truck) | Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Dry, or only a splash in the bottom | Dry tank |

Q: Bonnet open: crack the bleed screw on the fuel filter's head with the torque wrench and give the hand primer a few strokes. What comes out?

> Why we ask: A diesel's injection pump can't push air. Bleeding shows whether solid fuel reaches the filter: air means it must be bled, solid fuel means the fuel side is fine to there.

| Answer | Still suspected |
|---|---|
| Solid fuel, no bubbles (a sound truck) | Dry tank, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Air hisses out, or froth | Dry tank, Air in the fuel line, perishedFuelLine |
| Nothing: the primer sucks nothing up | Dry tank |

Q: Bonnet open: look at the fuel filter's glass bowl. What do you see?

> Why we ask: Water is heavier than diesel and settles at the bottom of the bowl as a clear layer under the fuel. Water won't burn, so a slug of it stops it.

| Answer | Still suspected |
|---|---|
| Just clean fuel (a sound truck) | Dry tank, Air in the fuel line, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| A layer of water under the fuel | Water in the fuel filter |

Q: Screw a spark plug out with the torque wrench and look at its tip. What is it like?

> Why we ask: A plug's tip tells how its cylinder burns. Tan and dry is healthy; black, wet and oily means the spark is shorting away and the cylinder isn't firing.

| Answer | Still suspected |
|---|---|
| Tan and dry (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Black, wet and oily | Fouled spark plugs |

Q: Screw the compression tester into a cylinder in place of its plug or injector and press the starter. Do the same for each. What does the worst one read?

> Why we ask: A diesel fires on the heat of squeezed air alone. Worn rings or valves let the squeeze leak away, so it spins freely and won't fire cold, and burns oil when it runs.

| Answer | Still suspected |
|---|---|
| All about the same, near full (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, stickingValve, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Well down on one or all | Worn engine, burntValve, blownHeadGasket |

Q: Start it, handbrake off, put it in first and drive off gently. What happens?

> Why we ask: This tests everything from the clutch to the wheels at once: whether drive gets through, and whether something is holding it back.

| Answer | Still suspected |
|---|---|
| It pulls away (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| The engine revs but it doesn't move | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs |
| It moves, but drags and labours | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs |
| It stalls | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs |

Q: Shine the torch on its sump, gearbox and axles, after it has stood and again after a run. What is dripping?

> Why we ask: Oil is dark and slippery; coolant is thin and watery. Where it drips from, and what it is, points to the part leaking.

| Answer | Still suspected |
|---|---|
| Nothing (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Dark oil | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs |
| Water or coolant | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs |
| Both | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs |

Q: Bonnet open, batteries good and its engine hot: put the spark tester on the coil's own (king) lead. What spark does it show?

> Why we ask: The coil turns 12 volts into the thousands that jump a plug's gap. A fat blue crack means the coil, points and condenser are working; a thin yellow thread or nothing points at them.

| Answer | Still suspected |
|---|---|
| A fat blue crack (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, timingOut, blockedJet, stuckFloat, badLead, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| A thin yellow thread | dirtyPoints, failedCondenser, weakCoil |
| Nothing | dirtyPoints |

Q: Unclip the distributor cap and lift it off. Look inside the cap and at the rotor arm. What do you see?

> Why we ask: The rotor arm carries the coil's spark round to each plug lead's post in the cap. A crack in either lets the spark track to earth before it reaches a plug.

| Answer | Still suspected |
|---|---|
| Both clean and whole (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| A fine crack in the cap, with a black track along it | crackedCap |
| The rotor arm is cracked through | none of these |

Q: Run your eye and fingers along each plug lead from the cap to its plug. What are they like?

> Why we ask: Each lead carries the spark to one plug. Perished insulation lets the spark jump to the engine instead, and that cylinder never fires.

| Answer | Still suspected |
|---|---|
| All supple and whole (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| One is cracked, perished or chafed through | badLead |

Q: Cap and rotor off: turn it until the points open fully and slide the feeler gauges into the gap. What do you find?

> Why we ask: The points switch the coil on and off to make each spark. Burnt and pitted, the gap closes up and the spark goes weak.

| Answer | Still suspected |
|---|---|
| About fifteen thou, clean faces (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| The gap closed up, the faces burnt and pitted | dirtyPoints |

Q: Take the condenser off the distributor and put the multimeter across it. What does it read?

> Why we ask: The condenser soaks up the spark that would jump across the points as they open. A failed one shorts or opens: a weak spark, and the points burn.

| Answer | Still suspected |
|---|---|
| A flick, then open (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Dead short, or nothing at all | failedCondenser |

Q: Start it, clip the timing light on the first plug lead and shine it on the crank pulley's marks. Where is the mark?

> Why we ask: The spark must come just before the piston reaches the top. Late, it is hard to start, gutless and runs hot; the timing light freezes the mark so you can see.

| Answer | Still suspected |
|---|---|
| On the pointer (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Well past it: late | timingOut |

Q: Take the carburettor's top off and look at the float, the main jet and the bowl. What do you find?

> Why we ask: The carburettor mixes the petrol with its air. Old petrol leaves varnish that gums it up, a speck blocks the main jet, and a stuck float floods it.

| Answer | Still suspected |
|---|---|
| Clean and free (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Varnished up with old petrol | none of these |
| The main jet blocked | blockedJet |
| The float stuck down, the bowl brimming | stuckFloat |

Q: Air filter off, ticking over: blip the throttle and watch the piston in the carburettor's throat. What does it do?

> Why we ask: A constant-depression carburettor's piston rises with its revs on a rubber diaphragm, opening the throat and lifting the needle out of the jet. Split, the piston stays down and it chokes revved.

| Answer | Still suspected |
|---|---|
| It lifts smartly with the revs (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, wornCamFollowers |
| It stays down, and it coughs | splitDiaphragm |

Q: Undo the wing nut and lift the air filter's lid. What's the element like?

> Why we ask: Every breath it takes comes through the air filter. Choked with dust, it can't get the air to burn its fuel: black smoke and no power under load.

| Answer | Still suspected |
|---|---|
| Clean enough (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Black and choked with dust | cloggedAirFilter |

Q: With it running, listen along the hose from the air filter to its engine, and flex it. What do you find?

> Why we ask: The intake hose carries the filtered air into it. A split lets dirty air hiss straight in, past the filter, and the dust wears its rings.

| Answer | Still suspected |
|---|---|
| Sound, no hiss (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| A split, hissing air in | splitIntakeHose |

Q: With fuel in its tank, put the torque wrench on the fuel pipe's nut at the filter (a petrol engine: at the carburettor) to crack it. How does the fuel come?

> Why we ask: The lift pump draws fuel from the tank through the gauze and the line. A strong flow means all of that is good; a dribble or froth points along it.

| Answer | Still suspected |
|---|---|
| A strong, steady flow (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, dribblingInjector, burntValve, stickingValve, blownHeadGasket, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Only a dribble | weakLiftPump, blockedGauze, crushedFuelLine |
| Frothy, full of air | perishedFuelLine |
| Nothing | none of these |

Q: Under its tank: undo the gauze's glass bowl and look at the gauze. What's it like?

> Why we ask: A gauze in the tank's outlet stops muck reaching the pump. Blocked, it starves at load and takes many strokes to prime.

| Answer | Still suspected |
|---|---|
| Clean (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Caked with rust and muck | blockedGauze |

Q: Take its injectors out and pop each one on the hand tester. How do they spray?

> Why we ask: An injector sprays a fine mist of diesel into its cylinder. One that dribbles makes that cylinder miss and smoke black.

| Answer | Still suspected |
|---|---|
| A crisp fine spray from each (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| One dribbles instead of spraying | dribblingInjector |

Q: Undo its fuel line at both ends and look along it in your hand. What's it like?

> Why we ask: The fuel line runs from its tank to its lift pump, under it. Crushed flat by a jack or a rock, it starves it at load; perished, it lets air in.

| Answer | Still suspected |
|---|---|
| Round, supple and whole (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, dribblingInjector, burntValve, stickingValve, blownHeadGasket, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Squashed flat in one place | crushedFuelLine |
| Cracked and perished | perishedFuelLine |

Q: Undo its final fuel filter's bowl and look at the element. What's it like?

> Why we ask: The final filter catches the finest dirt before its injection pump (a petrol engine's carburettor). Choked, a good flow reaches it but too little gets past: no power, and it dies when worked.

| Answer | Still suspected |
|---|---|
| Pale and clean (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, blownHeadGasket, crushedFuelLine, splitDiaphragm, wornCamFollowers |
| Dark brown and choked | blockedFinalFilter |

Q: Put the listening rod on its rocker cover with it ticking over cold. What do you hear?

> Why we ask: Its valves open and close with every turn. One sticking in its guide taps sharply, and its cylinder misses until it warms; worn cam followers leave every valve slack, a clatter all over.

| Answer | Still suspected |
|---|---|
| An even tick (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm |
| A sharp light tapping | stickingValve |
| A light clatter from every valve, warm or cold | wornCamFollowers |

Q: With it ticking over, hold a hand near the exhaust's mouth. How does it come?

> Why we ask: Each cylinder's exhaust comes in its turn. A burnt exhaust valve leaks: that cylinder's beat is a soft puff, the others' sharp.

| Answer | Still suspected |
|---|---|
| An even beat (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, stickingValve, blownHeadGasket, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| A soft puff on one beat, every turn | burntValve |

Q: Cold, take the radiator cap off, start it and watch the water in the neck. What do you see?

> Why we ask: The head gasket seals its cylinders from its water passages. Blown, the cylinders' gas is pushed into the water and bubbles up the neck.

| Answer | Still suspected |
|---|---|
| Still water (a sound truck) | Dry tank, Air in the fuel line, Water in the fuel filter, Worn engine, Fouled spark plugs, crackedCap, dirtyPoints, failedCondenser, timingOut, blockedJet, stuckFloat, badLead, weakCoil, cloggedAirFilter, splitIntakeHose, weakLiftPump, blockedGauze, perishedFuelLine, dribblingInjector, burntValve, stickingValve, crushedFuelLine, blockedFinalFilter, splitDiaphragm, wornCamFollowers |
| Bubbles rising steadily | blownHeadGasket |

## It runs hot

The water gauge climbs, it steams or loses water.

| Suspect | What the part does | How to fix |
|---|---|---|
| Leaking radiator | The radiator cools its water through thin tubes. A leak in them drips water under its nose, fast once it is hot. | [[diagnose-engine]] |
| timingOut | The distributor's position on the engine sets when each spark comes. Turned late, it's hard to start, gutless and runs hot. |  |
| blownHeadGasket | The head gasket seals the head to the block, between the cylinders and round the water passages. Blown, two cylinders lose their squeeze and gas gets in its water. |  |
| thermostatShut | The thermostat opens to send its water through the radiator once it's warm. Stuck shut, it boils. |  |
| failedWaterPump | The water pump pushes its water round the engine and radiator. Failed, it whines and it runs hot. |  |
| slackFanBelt | The fan belt drives its fan, water pump and dynamo. Slack, it slips and squeals: poor charge, hot under load. |  |
| snappedFanBelt | The fan belt drives its fan, water pump and dynamo. Snapped, nothing turns: it boils and doesn't charge. |  |
| perishedHose | Its top and bottom hoses join the engine to the radiator. Perished, they weep water once it's hot. |  |
| leakingWaterPump | The water pump's seal keeps its water in. Weeping, it drips coolant while it runs and slowly runs low. |  |
| blockedRadiatorFins | The radiator's fins give its heat to the air. Packed with mud, little air gets through and it runs hot working hard. |  |

Q: Get in, master switch on, and press the starter. What does it do?

> Why we ask: The starter is the first test of all: whether it turns, how fast, and whether it fires splits starting trouble into electrics, fuel and the engine itself.

| Answer | Still suspected |
|---|---|
| Nothing turns: a click, a clunk or nothing | none of these |
| It turns over slowly and won't fire | none of these |
| It turns over well but never fires | timingOut |
| It fires, then dies or runs rough and stops | blownHeadGasket |
| It starts and keeps running (a sound truck) | Leaking radiator, timingOut, blownHeadGasket, thermostatShut, failedWaterPump, slackFanBelt, snappedFanBelt, perishedHose, leakingWaterPump, blockedRadiatorFins |

Q: Screw the compression tester into a cylinder in place of its plug or injector and press the starter. Do the same for each. What does the worst one read?

> Why we ask: A diesel fires on the heat of squeezed air alone. Worn rings or valves let the squeeze leak away, so it spins freely and won't fire cold, and burns oil when it runs.

| Answer | Still suspected |
|---|---|
| All about the same, near full (a sound truck) | Leaking radiator, timingOut, thermostatShut, failedWaterPump, slackFanBelt, snappedFanBelt, perishedHose, leakingWaterPump, blockedRadiatorFins |
| Well down on one or all | blownHeadGasket |

Q: Shine the torch on its sump, gearbox and axles, after it has stood and again after a run. What is dripping?

> Why we ask: Oil is dark and slippery; coolant is thin and watery. Where it drips from, and what it is, points to the part leaking.

| Answer | Still suspected |
|---|---|
| Nothing (a sound truck) | timingOut, blownHeadGasket, thermostatShut, failedWaterPump, slackFanBelt, snappedFanBelt, perishedHose, leakingWaterPump, blockedRadiatorFins |
| Dark oil | none of these |
| Water or coolant | Leaking radiator |
| Both | Leaking radiator |

Q: Start it, clip the timing light on the first plug lead and shine it on the crank pulley's marks. Where is the mark?

> Why we ask: The spark must come just before the piston reaches the top. Late, it is hard to start, gutless and runs hot; the timing light freezes the mark so you can see.

| Answer | Still suspected |
|---|---|
| On the pointer (a sound truck) | Leaking radiator, blownHeadGasket, thermostatShut, failedWaterPump, slackFanBelt, snappedFanBelt, perishedHose, leakingWaterPump, blockedRadiatorFins |
| Well past it: late | timingOut |

Q: Cold, take the radiator cap off, start it and watch the water in the neck. What do you see?

> Why we ask: The head gasket seals its cylinders from its water passages. Blown, the cylinders' gas is pushed into the water and bubbles up the neck.

| Answer | Still suspected |
|---|---|
| Still water (a sound truck) | Leaking radiator, timingOut, thermostatShut, failedWaterPump, slackFanBelt, snappedFanBelt, perishedHose, leakingWaterPump, blockedRadiatorFins |
| Bubbles rising steadily | blownHeadGasket |

Q: Put the thermometer on its top and bottom hoses as it warms, and once it's hot. What do they do?

> Why we ask: Its thermostat stays shut until it is warm, then opens to let water through the radiator. Hot, both hoses are hot, the bottom one a little cooler.

| Answer | Still suspected |
|---|---|
| Both hot once it's warm, the bottom a little cooler (a sound truck) | Leaking radiator, timingOut, blownHeadGasket, failedWaterPump, slackFanBelt, snappedFanBelt, perishedHose, leakingWaterPump, blockedRadiatorFins |
| The top boiling hot, the bottom cold | thermostatShut |
| Neither ever gets properly hot | none of these |

Q: Put the listening rod on the water pump's body with it running. What do you hear?

> Why we ask: The water pump's impeller turns on a bearing behind its pulley. Failed, it whines and grinds and moves hardly any water.

| Answer | Still suspected |
|---|---|
| A smooth hum (a sound truck) | Leaking radiator, timingOut, blownHeadGasket, thermostatShut, slackFanBelt, snappedFanBelt, perishedHose, leakingWaterPump, blockedRadiatorFins |
| A whine and a grind | failedWaterPump |

Q: Press the fan belt midway between its pulleys. How far does it give?

> Why we ask: The fan belt drives the fan, the water pump and the dynamo. Slack, it slips and squeals; snapped, nothing turns.

| Answer | Still suspected |
|---|---|
| About half an inch (a sound truck) | Leaking radiator, timingOut, blownHeadGasket, thermostatShut, failedWaterPump, perishedHose, leakingWaterPump, blockedRadiatorFins |
| An inch and a half or more | slackFanBelt |
| There's no belt: it's snapped | snappedFanBelt |

Q: Once it's been hot, look along its radiator hoses. What do you find?

> Why we ask: The hoses carry its water between the engine and the radiator under pressure. Perished rubber weeps once it's hot.

| Answer | Still suspected |
|---|---|
| Dry and firm (a sound truck) | Leaking radiator, timingOut, blownHeadGasket, thermostatShut, failedWaterPump, slackFanBelt, snappedFanBelt, leakingWaterPump, blockedRadiatorFins |
| One wet, soft and cracked | perishedHose |

Q: Once it's run a while, shine the torch on the water pump's body, below its pulley. What do you see?

> Why we ask: The water pump's seal keeps the water off its bearing. Worn, it weeps out of a small tell-tale hole: a wet streak and a drip while it runs.

| Answer | Still suspected |
|---|---|
| Dry, an old stain at most (a sound truck) | Leaking radiator, timingOut, blownHeadGasket, thermostatShut, failedWaterPump, slackFanBelt, snappedFanBelt, perishedHose, blockedRadiatorFins |
| A wet streak and a drip from the tell-tale hole | leakingWaterPump |

Q: Shine the torch through its radiator's core from the engine side. What do you see?

> Why we ask: Air through the radiator's fins carries its heat away. Packed with mud and chaff, little gets through: fine at tick-over, hot working hard.

| Answer | Still suspected |
|---|---|
| Light through the fins (a sound truck) | Leaking radiator, timingOut, blownHeadGasket, thermostatShut, failedWaterPump, slackFanBelt, snappedFanBelt, perishedHose, leakingWaterPump |
| Packed solid with mud and chaff | blockedRadiatorFins |

Q: Start it and put the multimeter on its battery terminals while it runs.

> Why we ask: Running, the dynamo should lift its volts to its charging volts; at rest the meter only shows what the batteries hold.

| Answer | Still suspected |
|---|---|
| Up at its charging volts (a sound truck) | Leaking radiator, timingOut, blownHeadGasket, thermostatShut, failedWaterPump, slackFanBelt, perishedHose, leakingWaterPump, blockedRadiatorFins |
| Up a little, not all the way | none of these |
| No higher than at rest | snappedFanBelt |
| Well over its charging volts | none of these |

## It won't drive

The engine runs but it won't move, or drags and labours.

| Suspect | What the part does | How to fix |
|---|---|---|
| Stripped gearbox | The gearbox's toothed wheels carry the engine's turn to the wheels at a choice of speeds. Stripped teeth carry nothing. | [[diagnose-running-gear]] |
| Brakes rusted on | Each brake presses shoes against a drum turning with the wheel. Left standing wet, the shoes rust to the drum and hold the wheel. | [[diagnose-running-gear]] |
| Flat tyre | The tyre carries its weight on air. Let down, it sits on the rim's edge, drags and steers heavily. | [[diagnose-running-gear]] |
| Missing tyre | A wheel is a steel rim with a tyre on it. Without the tyre it runs on the bare rim. | [[diagnose-running-gear]] |
| Broken wheel | The steel rim holds the tyre's bead and its air. Cracked and buckled, it can't hold air at all. | [[diagnose-running-gear]] |

Q: Start it, handbrake off, put it in first and drive off gently. What happens?

> Why we ask: This tests everything from the clutch to the wheels at once: whether drive gets through, and whether something is holding it back.

| Answer | Still suspected |
|---|---|
| It pulls away (a sound truck) | Flat tyre, Missing tyre, Broken wheel |
| The engine revs but it doesn't move | Stripped gearbox, Brakes rusted on |
| It moves, but drags and labours | Brakes rusted on, Flat tyre, Missing tyre, Broken wheel |
| It stalls | Brakes rusted on |

Q: Jack up a wheel, handbrake off and out of gear, and put your empty hand on it to spin it. Do they all turn?

> Why we ask: Brake shoes that have stood wet for years rust to their drums. A wheel that won't turn by hand is held by its brake.

| Answer | Still suspected |
|---|---|
| They all spin (a sound truck) | Stripped gearbox, Flat tyre, Missing tyre, Broken wheel |
| One or more won't turn | Brakes rusted on |

Q: Sit in it and pull the handbrake lever up. Does it bite firmly after a few clicks?

> Why we ask: The handbrake works the rear brakes through a cable or linkage. When it stretches or the shoes wear, the lever comes right up and holds nothing.

| Answer | Still suspected |
|---|---|
| It bites after a few clicks (a sound truck) | Stripped gearbox, Brakes rusted on, Flat tyre, Missing tyre, Broken wheel |
| It comes right up and holds nothing | Brakes rusted on |

Q: Walk round it and look at every tyre and wheel. What is the worst you see?

> Why we ask: A soft tyre makes it sit low on that corner, drag and steer heavily. Looking first tells you whether it's air, the tyre or the wheel.

| Answer | Still suspected |
|---|---|
| All up and sound (a sound truck) | Stripped gearbox, Brakes rusted on |
| One is soft | none of these |
| One is flat | Flat tyre |
| A wheel with no tyre, on the bare rim | Missing tyre |
| A cracked, buckled rim | Broken wheel |

Q: Pump the worst tyre up with the foot pump, wait a couple of minutes, then put the pump's gauge on it again. Does it hold?

> Why we ask: A tyre that was just let down holds once pumped. A perished one leaks out through its cracks; a broken rim or a missing tyre won't take air at all.

| Answer | Still suspected |
|---|---|
| It holds (a sound truck) | Stripped gearbox, Brakes rusted on, Flat tyre |
| It goes soft again | none of these |
| It won't take air | Missing tyre, Broken wheel |

## It won't stay parked

The handbrake is on and it still rolls away.

| Suspect | What the part does | How to fix |
|---|---|---|
| Slack handbrake | The handbrake lever pulls the rear brake shoes on through a linkage. Stretched or worn, it comes right up and holds nothing. | [[diagnose-running-gear]] |

Q: Sit in it and pull the handbrake lever up. Does it bite firmly after a few clicks?

> Why we ask: The handbrake works the rear brakes through a cable or linkage. When it stretches or the shoes wear, the lever comes right up and holds nothing.

| Answer | Still suspected |
|---|---|
| It bites after a few clicks (a sound truck) | none of these |
| It comes right up and holds nothing | Slack handbrake |

## A tyre or wheel is wrong

It sits low on a corner, drags, or a tyre won't hold air.

| Suspect | What the part does | How to fix |
|---|---|---|
| Flat tyre | The tyre carries its weight on air. Let down, it sits on the rim's edge, drags and steers heavily. | [[diagnose-running-gear]] |
| Perished tyre | Rubber perishes with age and sun: fine cracks let the air seep out, however often it is pumped up. | [[diagnose-running-gear]] |
| Missing tyre | A wheel is a steel rim with a tyre on it. Without the tyre it runs on the bare rim. | [[diagnose-running-gear]] |
| Broken wheel | The steel rim holds the tyre's bead and its air. Cracked and buckled, it can't hold air at all. | [[diagnose-running-gear]] |

Q: Walk round it and look at every tyre and wheel. What is the worst you see?

> Why we ask: A soft tyre makes it sit low on that corner, drag and steer heavily. Looking first tells you whether it's air, the tyre or the wheel.

| Answer | Still suspected |
|---|---|
| All up and sound (a sound truck) | none of these |
| One is soft | Perished tyre |
| One is flat | Flat tyre, Perished tyre |
| A wheel with no tyre, on the bare rim | Missing tyre |
| A cracked, buckled rim | Broken wheel |

Q: Pump the worst tyre up with the foot pump, wait a couple of minutes, then put the pump's gauge on it again. Does it hold?

> Why we ask: A tyre that was just let down holds once pumped. A perished one leaks out through its cracks; a broken rim or a missing tyre won't take air at all.

| Answer | Still suspected |
|---|---|
| It holds (a sound truck) | Flat tyre |
| It goes soft again | Perished tyre |
| It won't take air | Missing tyre, Broken wheel |

## Oil or water on the floor

Drips or a puddle under it, or a level that keeps falling.

| Suspect | What the part does | How to fix |
|---|---|---|
| Leaking radiator | The radiator cools its water through thin tubes. A leak in them drips water under its nose, fast once it is hot. | [[diagnose-engine]] |
| perishedHose | Its top and bottom hoses join the engine to the radiator. Perished, they weep water once it's hot. |  |
| leakingWaterPump | The water pump's seal keeps its water in. Weeping, it drips coolant while it runs and slowly runs low. |  |
| Oil leak | Its engine is one piece, its oil sealed in by gaskets all round. A weep anywhere on it drips oil under it and its level falls. | [[diagnose-engine]] |
| Sump plug weeping | The sump plug lets the old oil out at an oil change. A copper washer under its head seals it; a loose plug or a flattened washer weeps. | [[diagnose-oil-leaks]] |
| Oil filter weeping | The oil filter cleans its oil as the pump pushes it round. A rubber seal on its rim seals it to the block, under pressure only while it runs. | [[diagnose-oil-leaks]] |
| Rocker cover gasket | The rocker cover keeps the oil the rockers splash about inside the top of its engine. A cork or rubber gasket seals it to the head. | [[diagnose-oil-leaks]] |
| Sump gasket | The sump is the pan under its engine that holds its oil. A gasket seals it to the block all the way round. | [[diagnose-oil-leaks]] |
| Rear crankshaft seal | The rear crankshaft seal keeps its oil in where the crankshaft comes out of the back of the engine to the flywheel and clutch. Oil past it soaks the clutch. | [[diagnose-oil-leaks]] |
| Head gasket (oil side) | The head gasket seals the head to the block: its fire, its water and its oil each in their own passages. Gone on its oil side, oil gets out at the joint and into its water. | [[diagnose-oil-leaks]] |

Q: Shine the torch on its sump, gearbox and axles, after it has stood and again after a run. What is dripping?

> Why we ask: Oil is dark and slippery; coolant is thin and watery. Where it drips from, and what it is, points to the part leaking.

| Answer | Still suspected |
|---|---|
| Nothing (a sound truck) | perishedHose, leakingWaterPump |
| Dark oil | Oil leak, Sump plug weeping, Oil filter weeping, Rocker cover gasket, Sump gasket, Rear crankshaft seal, Head gasket (oil side) |
| Water or coolant | Leaking radiator |
| Both | Leaking radiator, Oil leak, Sump plug weeping, Oil filter weeping, Rocker cover gasket, Sump gasket, Rear crankshaft seal, Head gasket (oil side) |

Q: Once it's been hot, look along its radiator hoses. What do you find?

> Why we ask: The hoses carry its water between the engine and the radiator under pressure. Perished rubber weeps once it's hot.

| Answer | Still suspected |
|---|---|
| Dry and firm (a sound truck) | Leaking radiator, leakingWaterPump, Oil leak, Sump plug weeping, Oil filter weeping, Rocker cover gasket, Sump gasket, Rear crankshaft seal, Head gasket (oil side) |
| One wet, soft and cracked | perishedHose |

Q: Once it's run a while, shine the torch on the water pump's body, below its pulley. What do you see?

> Why we ask: The water pump's seal keeps the water off its bearing. Worn, it weeps out of a small tell-tale hole: a wet streak and a drip while it runs.

| Answer | Still suspected |
|---|---|
| Dry, an old stain at most (a sound truck) | Leaking radiator, perishedHose, Oil leak, Sump plug weeping, Oil filter weeping, Rocker cover gasket, Sump gasket, Rear crankshaft seal, Head gasket (oil side) |
| A wet streak and a drip from the tell-tale hole | leakingWaterPump |

Q: Shine the torch on its sump, gearbox and axles, standing and then with it running. Where do the drops come from?

> Why we ask: Oil runs down and drops off the lowest point it reaches. Straight under the sump plug, off the engine and sump's edges, or from the bellhousing behind the engine each point to different leaks.

| Answer | Still suspected |
|---|---|
| No oil drops (a sound truck) | Leaking radiator, perishedHose, leakingWaterPump |
| Straight under the sump plug | Sump plug weeping |
| Off the engine or the sump's edges | Oil leak, Oil filter weeping, Rocker cover gasket, Sump gasket, Head gasket (oil side) |
| From the bellhousing, behind the engine | Rear crankshaft seal |

Q: Run it a minute or two, then wipe its engine with a rag. What is the highest part that is wet with fresh, shiny oil?

> Why we ask: Oil only runs down, so the top of the fresh oil is where it comes out. Cleaning first takes away the old grime and runs from before, so only the leak's own oil shows.

| Answer | Still suspected |
|---|---|
| Nothing goes wet (a sound truck) | Leaking radiator, perishedHose, leakingWaterPump, Oil leak |
| The rocker cover's edge, on top | Rocker cover gasket |
| The joint between head and block | Head gasket (oil side) |
| The oil filter | Oil filter weeping |
| The sump: its joint with the block, or its plug | Sump plug weeping, Sump gasket |
| Nothing on the engine: the bottom of the bellhousing | Rear crankshaft seal |

Q: With it cold, take the radiator cap off and look in the neck. What is there?

> Why we ask: Its water and its oil are kept apart by the head gasket. Where it has gone between them, oil gets into the water and churns into brown sludge under the cap.

| Answer | Still suspected |
|---|---|
| Clean water (a sound truck) | Leaking radiator, perishedHose, leakingWaterPump, Oil leak, Sump plug weeping, Oil filter weeping, Rocker cover gasket, Sump gasket, Rear crankshaft seal |
| Brown sludge, murky water | Head gasket (oil side) |

## Its batteries keep going flat

It was fine yesterday and today the batteries are down.

| Suspect | What the part does | How to fix |
|---|---|---|
| Flat batteries | The two 12 V batteries store the charge that turns the starter and lights the lamps. Old ones lose the strength to hold it. | [[diagnose-electrics]] |
| Damp starter | The starter and dynamo sit low on the engine. After a ford they stay wet, and current leaks away across them. | [[diagnose-electrics]] |
| slackFanBelt | The fan belt drives its fan, water pump and dynamo. Slack, it slips and squeals: poor charge, hot under load. |  |
| snappedFanBelt | The fan belt drives its fan, water pump and dynamo. Snapped, nothing turns: it boils and doesn't charge. |  |

Q: Get in, master switch on, and press the starter. What does it do?

> Why we ask: The starter is the first test of all: whether it turns, how fast, and whether it fires splits starting trouble into electrics, fuel and the engine itself.

| Answer | Still suspected |
|---|---|
| Nothing turns: a click, a clunk or nothing | Flat batteries, Damp starter |
| It turns over slowly and won't fire | Flat batteries, Damp starter |
| It turns over well but never fires | Damp starter |
| It fires, then dies or runs rough and stops | none of these |
| It starts and keeps running (a sound truck) | Damp starter, slackFanBelt, snappedFanBelt |

Q: Open the battery locker and put the multimeter on its terminals. What does it read?

> Why we ask: Two 12 V batteries in series make 24 V. A sound pair reads a little over 24 V at rest; under it they can't turn a big diesel.

| Answer | Still suspected |
|---|---|
| 24 V or more (a sound truck) | Damp starter, slackFanBelt, snappedFanBelt |
| Under 24 V | Flat batteries, Damp starter |

Q: Keep the multimeter on its battery terminals and press the starter for a few seconds. What do the volts do?

> Why we ask: A tired battery can read fine at rest and collapse the moment the starter pulls 500 amps from it. Good batteries dip a little and hold.

| Answer | Still suspected |
|---|---|
| They dip a little and hold (a sound truck) | Damp starter, slackFanBelt, snappedFanBelt |
| They collapse towards nothing | Flat batteries, Damp starter |

Q: Watch its exhaust stack while it turns over. Any smoke?

> Why we ask: Smoke while cranking means fuel is reaching the cylinders and being squirted in, even if it doesn't catch. No smoke at all means no fuel is getting there.

| Answer | Still suspected |
|---|---|
| Puffs of white or grey smoke (a sound truck) | Flat batteries, Damp starter, slackFanBelt, snappedFanBelt |
| No smoke at all | Flat batteries, Damp starter |

Q: Bonnet open: look at its starter motor and dynamo. Dry, or beads of water on them?

> Why we ask: After a ford, water on the starter and dynamo lets current leak away: the starter turns weakly and the batteries run down overnight.

| Answer | Still suspected |
|---|---|
| Dry (a sound truck) | Flat batteries, slackFanBelt, snappedFanBelt |
| Beads of water on them | Damp starter |

Q: Start it, handbrake off, put it in first and drive off gently. What happens?

> Why we ask: This tests everything from the clutch to the wheels at once: whether drive gets through, and whether something is holding it back.

| Answer | Still suspected |
|---|---|
| It pulls away (a sound truck) | Flat batteries, Damp starter, slackFanBelt, snappedFanBelt |
| The engine revs but it doesn't move | Flat batteries, Damp starter |
| It moves, but drags and labours | Flat batteries, Damp starter |
| It stalls | Flat batteries, Damp starter |

Q: Shine the torch on its sump, gearbox and axles, after it has stood and again after a run. What is dripping?

> Why we ask: Oil is dark and slippery; coolant is thin and watery. Where it drips from, and what it is, points to the part leaking.

| Answer | Still suspected |
|---|---|
| Nothing (a sound truck) | Flat batteries, Damp starter, slackFanBelt, snappedFanBelt |
| Dark oil | Flat batteries, Damp starter |
| Water or coolant | Flat batteries, Damp starter |
| Both | Flat batteries, Damp starter |

Q: Press the fan belt midway between its pulleys. How far does it give?

> Why we ask: The fan belt drives the fan, the water pump and the dynamo. Slack, it slips and squeals; snapped, nothing turns.

| Answer | Still suspected |
|---|---|
| About half an inch (a sound truck) | Flat batteries, Damp starter |
| An inch and a half or more | slackFanBelt |
| There's no belt: it's snapped | snappedFanBelt |

Q: Start it and put the multimeter on its battery terminals while it runs.

> Why we ask: Running, the dynamo should lift its volts to its charging volts; at rest the meter only shows what the batteries hold.

| Answer | Still suspected |
|---|---|
| Up at its charging volts (a sound truck) | Flat batteries, Damp starter, slackFanBelt |
| Up a little, not all the way | none of these |
| No higher than at rest | snappedFanBelt |
| Well over its charging volts | none of these |

## A new noise

A knock, whine, squeal or rumble it didn't make before.

| Suspect | What the part does | How to fix |
|---|---|---|
| splitIntakeHose | The intake hose carries the filtered air into its engine. Split, dirty air gets in past the filter. |  |
| burntValve | Each cylinder's exhaust valve seals it on the squeeze. Burnt, it leaks and the cylinder misses. |  |
| stickingValve | Its valves slide in guides in the head. One sticking taps from the top and misses cold. |  |
| wornBearings | The big-end bearings let the connecting rods turn on the crank on a film of oil. Worn, they knock and let the pressure go. |  |
| failedWaterPump | The water pump pushes its water round the engine and radiator. Failed, it whines and it runs hot. |  |
| slackFanBelt | The fan belt drives its fan, water pump and dynamo. Slack, it slips and squeals: poor charge, hot under load. |  |
| wornCamFollowers | The cam followers ride on the camshaft and push the valves open. Worn, every valve lifts short: a clatter from the top and little power revved. |  |
| blowingManifold | The exhaust manifold bolts to the head over a gasket. Blowing, it chuffs with every beat and soots up the joint. |  |

Q: Screw the compression tester into a cylinder in place of its plug or injector and press the starter. Do the same for each. What does the worst one read?

> Why we ask: A diesel fires on the heat of squeezed air alone. Worn rings or valves let the squeeze leak away, so it spins freely and won't fire cold, and burns oil when it runs.

| Answer | Still suspected |
|---|---|
| All about the same, near full (a sound truck) | splitIntakeHose, stickingValve, wornBearings, failedWaterPump, slackFanBelt, wornCamFollowers, blowingManifold |
| Well down on one or all | burntValve |

Q: With it running, listen along the hose from the air filter to its engine, and flex it. What do you find?

> Why we ask: The intake hose carries the filtered air into it. A split lets dirty air hiss straight in, past the filter, and the dust wears its rings.

| Answer | Still suspected |
|---|---|
| Sound, no hiss (a sound truck) | burntValve, stickingValve, wornBearings, failedWaterPump, slackFanBelt, wornCamFollowers, blowingManifold |
| A split, hissing air in | splitIntakeHose |

Q: Screw the test oil gauge into the gallery port and run it till it's hot. What does it read at tick-over, and revved?

> Why we ask: Its oil pump pushes oil round the bearings; the pressure shows how well it keeps up. Where it is low (tick-over or revved) says which part is letting it go.

| Answer | Still suspected |
|---|---|
| Good at tick-over, rising well with revs (a sound truck) | splitIntakeHose, burntValve, stickingValve, failedWaterPump, slackFanBelt, wornCamFollowers, blowingManifold |
| Low hot at tick-over | wornBearings |
| Fine at tick-over, never rising with revs | none of these |
| Nothing | none of these |

Q: Start it, then put the listening rod low on its block. What do you hear?

> Why we ask: The crank turns in big-end bearings on a film of oil. Worn, they knock with every turn, deep down and worse under load.

| Answer | Still suspected |
|---|---|
| An even whirr (a sound truck) | splitIntakeHose, burntValve, stickingValve, failedWaterPump, slackFanBelt, wornCamFollowers, blowingManifold |
| A deep knock with its revs | wornBearings |

Q: Put the listening rod on its rocker cover with it ticking over cold. What do you hear?

> Why we ask: Its valves open and close with every turn. One sticking in its guide taps sharply, and its cylinder misses until it warms; worn cam followers leave every valve slack, a clatter all over.

| Answer | Still suspected |
|---|---|
| An even tick (a sound truck) | splitIntakeHose, burntValve, wornBearings, failedWaterPump, slackFanBelt, blowingManifold |
| A sharp light tapping | stickingValve |
| A light clatter from every valve, warm or cold | wornCamFollowers |

Q: With it ticking over, hold a hand near the exhaust's mouth. How does it come?

> Why we ask: Each cylinder's exhaust comes in its turn. A burnt exhaust valve leaks: that cylinder's beat is a soft puff, the others' sharp.

| Answer | Still suspected |
|---|---|
| An even beat (a sound truck) | splitIntakeHose, stickingValve, wornBearings, failedWaterPump, slackFanBelt, wornCamFollowers, blowingManifold |
| A soft puff on one beat, every turn | burntValve |

Q: With it running, shine the torch on the joint where the exhaust manifold bolts to its head. What do you see?

> Why we ask: The exhaust manifold takes its burnt gas from each port to the pipe. A blowing joint chuffs with every beat and leaves black soot round its gasket.

| Answer | Still suspected |
|---|---|
| A clean, dry joint (a sound truck) | splitIntakeHose, burntValve, stickingValve, wornBearings, failedWaterPump, slackFanBelt, wornCamFollowers |
| Black soot round the joint, chuffing with each beat | blowingManifold |

Q: Put the listening rod on the water pump's body with it running. What do you hear?

> Why we ask: The water pump's impeller turns on a bearing behind its pulley. Failed, it whines and grinds and moves hardly any water.

| Answer | Still suspected |
|---|---|
| A smooth hum (a sound truck) | splitIntakeHose, burntValve, stickingValve, wornBearings, slackFanBelt, wornCamFollowers, blowingManifold |
| A whine and a grind | failedWaterPump |

Q: Press the fan belt midway between its pulleys. How far does it give?

> Why we ask: The fan belt drives the fan, the water pump and the dynamo. Slack, it slips and squeals; snapped, nothing turns.

| Answer | Still suspected |
|---|---|
| About half an inch (a sound truck) | splitIntakeHose, burntValve, stickingValve, wornBearings, failedWaterPump, wornCamFollowers, blowingManifold |
| An inch and a half or more | slackFanBelt |
| There's no belt: it's snapped | none of these |

## Its oil pressure is low

The oil gauge sits low, worst hot at tick-over, or the oil light flickers.

| Suspect | What the part does | How to fix |
|---|---|---|
| wornBearings | The big-end bearings let the connecting rods turn on the crank on a film of oil. Worn, they knock and let the pressure go. |  |
| wornOilPump | The oil pump in its sump pushes oil round its bearings. Worn, its gears slip and the pressure falls. |  |
| stuckReliefValve | The relief valve caps its oil pressure by letting oil back to the sump. Stuck open, it never rises. |  |
| blockedOilFilter | The oil filter cleans its oil. Blocked, its bypass opens: pressure sags and dirt goes round. |  |
| blockedPickupScreen | The oil pump draws through a screen on its pickup in the sump. Sludged, it can't draw enough and the pressure falls hot. |  |

Q: Screw the test oil gauge into the gallery port and run it till it's hot. What does it read at tick-over, and revved?

> Why we ask: Its oil pump pushes oil round the bearings; the pressure shows how well it keeps up. Where it is low (tick-over or revved) says which part is letting it go.

| Answer | Still suspected |
|---|---|
| Good at tick-over, rising well with revs (a sound truck) | blockedOilFilter |
| Low hot at tick-over | wornBearings, wornOilPump, stuckReliefValve, blockedPickupScreen |
| Fine at tick-over, never rising with revs | blockedOilFilter |
| Nothing | none of these |

Q: Spin the oil filter off and cut it open. What's inside?

> Why we ask: The oil filter catches dirt before it reaches the bearings. Blocked, its bypass opens: the pressure sags with revs and dirty oil goes round.

| Answer | Still suspected |
|---|---|
| Clean paper (a sound truck) | wornBearings, wornOilPump, stuckReliefValve, blockedPickupScreen |
| Packed solid with sludge | blockedOilFilter |

Q: Unscrew the relief valve's cap and draw out its plunger. Does it move freely?

> Why we ask: The relief valve lets oil back to the sump once the pressure is high enough. Stuck open, the pressure never rises with its revs.

| Answer | Still suspected |
|---|---|
| Slides freely and seats (a sound truck) | wornBearings, wornOilPump, blockedOilFilter, blockedPickupScreen |
| Stuck open with sludge | stuckReliefValve |

Q: Drain its oil, drop the sump and look at the oil pump's gears. What are they like?

> Why we ask: The oil pump's gears push the oil round. Worn, the oil slips past them, worst when it is hot and thin.

| Answer | Still suspected |
|---|---|
| Tight in their housing (a sound truck) | wornBearings, stuckReliefValve, blockedOilFilter, blockedPickupScreen |
| Scored, with daylight round them | wornOilPump |

Q: Drain its oil, drop the sump and look at the screen on the oil pump's pickup. What's it like?

> Why we ask: The pickup draws its oil from the bottom of the sump through a mesh screen. Sludged over, the pump can't draw enough: low pressure hot, worse revved.

| Answer | Still suspected |
|---|---|
| Clear mesh (a sound truck) | wornBearings, wornOilPump, stuckReliefValve, blockedOilFilter |
| Caked over with black sludge | blockedPickupScreen |

Q: Start it, then put the listening rod low on its block. What do you hear?

> Why we ask: The crank turns in big-end bearings on a film of oil. Worn, they knock with every turn, deep down and worse under load.

| Answer | Still suspected |
|---|---|
| An even whirr (a sound truck) | wornOilPump, stuckReliefValve, blockedOilFilter, blockedPickupScreen |
| A deep knock with its revs | wornBearings |

## It never warms up

The water gauge stays low however long it runs, and the cab heater blows cold.

| Suspect | What the part does | How to fix |
|---|---|---|
| thermostatOpen | The thermostat keeps its water in the engine till it's warm. Stuck open, it never warms up. |  |

Q: Put the thermometer on its top and bottom hoses as it warms, and once it's hot. What do they do?

> Why we ask: Its thermostat stays shut until it is warm, then opens to let water through the radiator. Hot, both hoses are hot, the bottom one a little cooler.

| Answer | Still suspected |
|---|---|
| Both hot once it's warm, the bottom a little cooler (a sound truck) | none of these |
| The top boiling hot, the bottom cold | none of these |
| Neither ever gets properly hot | thermostatOpen |

## Its lamps are wrong

A headlamp is dark, both are, or they are dim and yellow.

| Suspect | What the part does | How to fix |
|---|---|---|
| blownFuse | Each lamp circuit runs through a glass fuse in the fuse box on its left inner wing; it blows to save the wiring. |  |
| deadBulb | Each headlamp's bulb sits in the lamp, its filament lit by its volts. |  |
| badEarth | The earth strap is the way home for every current to its batteries. |  |

Q: Master switch and lamps on, engine off: look at the headlamps. How bright are they?

> Why we ask: A lamp needs its fuse, its bulb and a good earth: which lamps are out, and how bright the rest are, says which.

| Answer | Still suspected |
|---|---|
| Both bright (a sound truck) | none of these |
| Both lit but dim and yellow | badEarth |
| One lit, one dark | deadBulb |
| Both dark | blownFuse |

Q: Start it and put the multimeter on its battery terminals while it runs.

> Why we ask: Running, the dynamo should lift its volts to its charging volts; at rest the meter only shows what the batteries hold.

| Answer | Still suspected |
|---|---|
| Up at its charging volts (a sound truck) | blownFuse, deadBulb, badEarth |
| Up a little, not all the way | badEarth |
| No higher than at rest | none of these |
| Well over its charging volts | none of these |

Q: Shine the torch on the earth strap from the back of its engine to its frame.

> Why we ask: Every current goes home through its frame; the engine's way there is one braided strap, and a corroded one starves everything.

| Answer | Still suspected |
|---|---|
| Clean and tight (a sound truck) | blownFuse, deadBulb |
| Green, frayed or eaten through | badEarth |

## Its batteries don't charge

Running, the meter shows no charge, or too much and the batteries boil.

| Suspect | What the part does | How to fix |
|---|---|---|
| badEarth | The earth strap is the way home for every current to its batteries. |  |
| wornDynamo | The dynamo, belted to its engine, makes the current that charges its batteries running. |  |
| deadRegulator | The control box (regulator) passes the dynamo's charge to the batteries and holds the volts steady. |  |
| overcharging | The control box's points cut the charge back once the batteries are full; stuck shut, they never do. |  |

Q: Master switch and lamps on, engine off: look at the headlamps. How bright are they?

> Why we ask: A lamp needs its fuse, its bulb and a good earth: which lamps are out, and how bright the rest are, says which.

| Answer | Still suspected |
|---|---|
| Both bright (a sound truck) | wornDynamo, deadRegulator, overcharging |
| Both lit but dim and yellow | badEarth |
| One lit, one dark | none of these |
| Both dark | none of these |

Q: Start it and put the multimeter on its battery terminals while it runs.

> Why we ask: Running, the dynamo should lift its volts to its charging volts; at rest the meter only shows what the batteries hold.

| Answer | Still suspected |
|---|---|
| Up at its charging volts (a sound truck) | badEarth |
| Up a little, not all the way | badEarth |
| No higher than at rest | wornDynamo, deadRegulator |
| Well over its charging volts | overcharging |

Q: Running: put the multimeter on the dynamo.

> Why we ask: If the dynamo makes its volts there, the dynamo is good and the fault is between it and the batteries: the control box.

| Answer | Still suspected |
|---|---|
| It makes its volts (a sound truck) | badEarth, deadRegulator, overcharging |
| Nothing | wornDynamo |

Q: Shine the torch on the earth strap from the back of its engine to its frame.

> Why we ask: Every current goes home through its frame; the engine's way there is one braided strap, and a corroded one starves everything.

| Answer | Still suspected |
|---|---|
| Clean and tight (a sound truck) | wornDynamo, deadRegulator, overcharging |
| Green, frayed or eaten through | badEarth |

## Its clutch, gears or drive are wrong

It slips, lurches off and stalls, jumps out of gear, low range or the front drive won't go in, or the engine pulls and the wheels don't.

| Suspect | What the part does | How to fix |
|---|---|---|
| stuckClutch | The clutch plate, pressed between flywheel and pressure plate, joins the engine to the gearbox. |  |
| slippingClutch | The clutch plate's linings grip the flywheel; worn thin, they slip under load. |  |
| wornSynchro | The gearbox's synchromesh matches speeds as a gear goes in and helps hold it there. |  |
| bentTransferLinkage | Rods from its range and front drive levers work the transfer box on the back of its gearbox: low range for crawling, and the drive to its front axle. |  |
| brokenHalfShaft | A half shaft takes the drive from the differential out to each rear wheel. |  |

Q: Running, handbrake on and your foot hard on the brake: put it in first. Does it stay running?

> Why we ask: With the pedal down the clutch should part the engine from the gearbox; a plate rusted to the flywheel can't let go.

| Answer | Still suspected |
|---|---|
| It idles on (a sound truck) | slippingClutch, wornSynchro, bentTransferLinkage, brokenHalfShaft |
| It lurches and stalls | stuckClutch |

Q: The stall test: running, handbrake on and the brake hard down, top gear, then the throttle right down for a few seconds.

> Why we ask: A sound clutch can't slip against the brakes, so it pulls the revs right down or stalls it; a worn one lets the engine race.

| Answer | Still suspected |
|---|---|
| The revs are pulled down (a sound truck) | stuckClutch, wornSynchro, bentTransferLinkage, brokenHalfShaft |
| The revs rise and it doesn't stall | slippingClutch, brokenHalfShaft |

Q: Drive it up into third, then lift right off the throttle. Does it stay in gear?

> Why we ask: The synchromesh cones and the gears' dogs hold it in gear on the overrun; worn, they push the gear back out.

| Answer | Still suspected |
|---|---|
| It stays in gear (a sound truck) | stuckClutch, slippingClutch, bentTransferLinkage, brokenHalfShaft |
| It jumps out of gear | wornSynchro, brokenHalfShaft |

Q: Stopped and running, clutch down: move the range lever to low, then the front drive lever in. Does each go into its notch?

> Why we ask: The two levers work its transfer box, on the back of its gearbox, through rods underneath; a lever that stops short of its notch is a bent rod, not a worn box.

| Answer | Still suspected |
|---|---|
| Both go in (a sound truck) | stuckClutch, slippingClutch, wornSynchro, brokenHalfShaft |
| A lever stops short | bentTransferLinkage |

Q: Jack its rear wheels clear, start it and put it in first. Do the rear wheels turn?

> Why we ask: The propeller shaft drives the axle's differential, and a half shaft each side takes it to the wheel; a snapped one turns nothing, and on an open diff neither wheel gets drive.

| Answer | Still suspected |
|---|---|
| They turn (a sound truck) | stuckClutch, slippingClutch, wornSynchro, bentTransferLinkage |
| They stay still | brokenHalfShaft |

## A noise from underneath

A squeal, whine, rumble or clunk from under it, or a vibration that grows with its speed, as it runs or drives.

| Suspect | What the part does | How to fix |
|---|---|---|
| wornReleaseBearing | The release bearing pushes on the clutch's fingers when the pedal goes down. |  |
| lowGearboxOil | The gearbox's gears run in gear oil up to its level plug. |  |
| lowAxleOil | The rear axle's crown wheel and pinion run in gear oil up to its filler plug. |  |
| wornJoint | A universal joint at each end of a propeller shaft lets it bend as its axle moves. |  |
| bentPropShaft | A propeller shaft takes the drive from its transfer box to each axle; it must run true at the speed of its wheels times the axle's gearing. |  |
| rumblingBearing | Each wheel turns on its hub's bearings. |  |
| wornShackle | A shackle hangs each spring's back eye from its frame and lets the spring flex. |  |

Q: Running at a standstill: put the listening rod on the clutch housing. What do you hear?

> Why we ask: The release bearing turns against the clutch's springs; worn, it squeals or rumbles while it presses.

| Answer | Still suspected |
|---|---|
| Quiet (a sound truck) | lowGearboxOil, lowAxleOil, wornJoint, bentPropShaft, rumblingBearing, wornShackle |
| A squeal or rumble | wornReleaseBearing |

Q: Put the torque wrench on the gearbox's level plug and take it out. Does oil come to the hole?

> Why we ask: A gearbox full to its level plug runs quiet; low, its gears and bearings whine and wear.

| Answer | Still suspected |
|---|---|
| Up to the plug (a sound truck) | wornReleaseBearing, lowAxleOil, wornJoint, bentPropShaft, rumblingBearing, wornShackle |
| Low: nothing at the hole | lowGearboxOil |

Q: Put the torque wrench on each rear axle's filler plug and take it out. Does oil come to the hole?

> Why we ask: The axle's crown wheel and pinion run in gear oil; low, they whine, worst off the throttle.

| Answer | Still suspected |
|---|---|
| Up to the plug (a sound truck) | wornReleaseBearing, lowGearboxOil, wornJoint, bentPropShaft, rumblingBearing, wornShackle |
| Low | lowAxleOil |

Q: Under it: put your empty hand on each propeller shaft and twist it against its axle.

> Why we ask: A universal joint lets the shaft bend as its axle moves; worn, it has slack that clunks as the drive takes up.

| Answer | Still suspected |
|---|---|
| No slack (a sound truck) | wornReleaseBearing, lowGearboxOil, lowAxleOil, bentPropShaft, rumblingBearing, wornShackle |
| Slack that clunks | wornJoint |

Q: Jack its rear wheels clear, start it and put it in first: watch the rear propeller shaft turn. Does it run true?

> Why we ask: A true shaft is a steady blur as it turns; one bent out of true wobbles along its length, and shakes its harder the faster it goes.

| Answer | Still suspected |
|---|---|
| It runs true (a sound truck) | wornReleaseBearing, lowGearboxOil, lowAxleOil, wornJoint, rumblingBearing, wornShackle |
| It wobbles along its length | bentPropShaft |

Q: Jack a wheel clear and put your empty hand on it to rock it top and bottom.

> Why we ask: Its wheel turns on bearings in its hub; worn, they rumble with road speed, run hot and let the wheel rock.

| Answer | Still suspected |
|---|---|
| No movement (a sound truck) | wornReleaseBearing, lowGearboxOil, lowAxleOil, wornJoint, bentPropShaft, wornShackle |
| One rocks on its hub | rumblingBearing |

Q: Jack its frame, then put your empty hand on each spring's shackle and watch the back eye.

> Why we ask: The shackle lets the spring grow longer as it flattens; worn pins clunk over every bump.

| Answer | Still suspected |
|---|---|
| Tight (a sound truck) | wornReleaseBearing, lowGearboxOil, lowAxleOil, wornJoint, bentPropShaft, rumblingBearing |
| A shackle moves on its pins | wornShackle |

## Its brakes are wrong

Weak, spongy or sinking brakes, one that drags or pulls, or oil inside a wheel.

| Suspect | What the part does | How to fix |
|---|---|---|
| wornShoes | Brake shoes push their linings out against the drum to stop the wheel. |  |
| seizedShoe | Each shoe pivots at its foot so the springs can pull it off the drum. |  |
| oilyShoes | The linings grip only dry; oil on them makes them slide. |  |
| brakeFluidLeak | A flexible rubber hose takes the brake fluid to each wheel's cylinder as the axle moves. |  |
| airInBrakes | The master cylinder pushes fluid down the pipes to each brake; fluid doesn't squash, air does. |  |
| leakingAxleSeal | An oil seal at the end of each half shaft keeps the axle's oil in. |  |

Q: Put your empty hand on the master cylinder and look at the brake fluid in its see-through reservoir.

> Why we ask: The brakes are pushed by fluid; the reservoir drops only when it leaks out somewhere.

| Answer | Still suspected |
|---|---|
| Up to the line (a sound truck) | wornShoes, seizedShoe, oilyShoes, airInBrakes, leakingAxleSeal |
| Below it | brakeFluidLeak |

Q: Sitting in the cab and stood still, push the brake pedal right down.

> Why we ask: Fluid doesn't squash, so the pedal should stop firm; air squashes and makes it spongy, and with too little fluid it goes towards the floor.

| Answer | Still suspected |
|---|---|
| Firm, high up (a sound truck) | wornShoes, seizedShoe, oilyShoes, brakeFluidLeak, leakingAxleSeal |
| Spongy | airInBrakes |
| It sinks towards the floor | none of these |

Q: Take a wheel and its brake drum off, then put your empty hand on the brake shoes to look at them.

> Why we ask: The shoes' linings rub on the drum to stop it; worn thin they grind and barely bite, and oil on them makes them slide.

| Answer | Still suspected |
|---|---|
| Good thick linings (a sound truck) | seizedShoe, brakeFluidLeak, airInBrakes, leakingAxleSeal |
| Worn to the rivets | wornShoes |
| Soaked in oil | oilyShoes, leakingAxleSeal |

Q: Jack a wheel clear, out of gear and the handbrake off, and put your empty hand on it to turn it.

> Why we ask: A brake should let go when the pedal does; a shoe seized on its pivot drags all the time, heats its drum and pulls it to that side.

| Answer | Still suspected |
|---|---|
| They all turn freely (a sound truck) | wornShoes, oilyShoes, brakeFluidLeak, airInBrakes, leakingAxleSeal |
| One drags | seizedShoe |

Q: Shine the torch on the inside of each rear wheel, at the brake's backplate.

> Why we ask: The half shaft's oil seal keeps the axle's oil in; past it, gear oil runs down the backplate, drips, and in time soaks that wheel's brake.

| Answer | Still suspected |
|---|---|
| Dry (a sound truck) | wornShoes, seizedShoe, oilyShoes, brakeFluidLeak, airInBrakes |
| Wet with oil | leakingAxleSeal |

## Its air gauge is wrong

The AIR gauge on its dash builds slowly after a start, or falls once it stops, and its brakes are heavy and weak till it's up.

| Suspect | What the part does | How to fix |
|---|---|---|
| weakAirCompressor | Its brake air compressor, driven off its engine, pumps the reservoir up for the air that helps its brake pedal. |  |
| leakingBrakeAirLine | The brake air line takes the compressor's air to the reservoir under its cab and on to the brake booster by the master cylinder. |  |

Q: With the AIR gauge low (stood a night), start it and hold a fast idle on the hand throttle, stood still. Does the gauge reach about 120, the governor cutting out, inside two minutes?

> Why we ask: Its engine drives the brake air compressor; a sound one fills the reservoir to the governor's cut-out well inside two minutes. A tired pump, or a line leaking as fast as it fills, is slow or never gets there.

| Answer | Still suspected |
|---|---|
| Up to 120 inside two minutes (a sound truck) | none of these |
| It gets there, but slowly | weakAirCompressor, leakingBrakeAirLine |
| It stops short and never gets there | weakAirCompressor, leakingBrakeAirLine |

Q: With the AIR gauge up, stop its engine and leave its two minutes, foot off the brake. Does the gauge hold?

> Why we ask: With the engine stopped nothing fills the reservoir, so a gauge that falls is air getting out: a leak in the line or at a union.

| Answer | Still suspected |
|---|---|
| It holds (a sound truck) | weakAirCompressor |
| It falls | leakingBrakeAirLine |

Q: Running, the AIR gauge up: put the listening rod on the brake air line and the reservoir under its cab. Any hiss?

> Why we ask: Air escaping at a cracked union hisses where it leaks, loudest with the reservoir full.

| Answer | Still suspected |
|---|---|
| Quiet (a sound truck) | weakAirCompressor |
| It hisses | leakingBrakeAirLine |

## Its steering or springs are wrong

Play in the steering wheel, it wanders or knocks, a corner sits low, it bounces on, or its rear wheels scrub round tight turns.

| Suspect | What the part does | How to fix |
|---|---|---|
| stuckDiffLock | The diff lock joins its two rear wheels together for mud; switched off, a spring frees them so each can run at its own speed round a bend. |  |
| wornShackle | A shackle hangs each spring's back eye from its frame and lets the spring flex. |  |
| wornTrackRodEnd | The track rod ties the two front wheels to steer together, a ball joint each end. |  |
| wornSteeringBox | The steering box turns the steering wheel's turns into the drop arm's swing. |  |
| brokenLeaf | Each leaf spring is a stack of steel leaves that carries its corner. |  |
| leakingDamper | A telescopic damper at each wheel stops the spring bouncing. |  |

Q: Running, the diff lock switch off: drive it slowly round in a circle on full lock, on firm ground. How do its rear wheels go round?

> Why we ask: On a turn the outer rear wheel has further to go than the inner; the differential lets it run faster. Locked together, one must scrub and hop, and the steering fights you.

| Answer | Still suspected |
|---|---|
| Freely and quietly (a sound truck) | wornShackle, wornTrackRodEnd, wornSteeringBox, brokenLeaf, leakingDamper |
| They scrub and hop, and the steering fights back | stuckDiffLock |

Q: Jack its frame, then put your empty hand on each spring's shackle and watch the back eye.

> Why we ask: The shackle lets the spring grow longer as it flattens; worn pins clunk over every bump.

| Answer | Still suspected |
|---|---|
| Tight (a sound truck) | stuckDiffLock, wornTrackRodEnd, wornSteeringBox, brokenLeaf, leakingDamper |
| A shackle moves on its pins | wornShackle |

Q: Its wheels on the ground and stood still, rock the steering wheel to and fro a couple of times. How far before the road wheels move?

> Why we ask: The steering wheel turns the box, the box the drop arm, the drag link and track rod the wheels; every worn joint adds slack.

| Answer | Still suspected |
|---|---|
| They move almost at once (a sound truck) | stuckDiffLock, wornShackle, brokenLeaf, leakingDamper |
| A lot of slack first | wornTrackRodEnd, wornSteeringBox |

Q: Put your empty hand on each track rod end and push it to and fro.

> Why we ask: Each track rod end is a ball joint; worn, the rod moves before the wheel does, and it knocks.

| Answer | Still suspected |
|---|---|
| They move together (a sound truck) | stuckDiffLock, wornShackle, wornSteeringBox, brokenLeaf, leakingDamper |
| One knocks and moves first | wornTrackRodEnd |

Q: Put your empty hand on the steering box's drop arm and push it to and fro.

> Why we ask: If the drop arm lags the steering wheel, the slack is inside the box.

| Answer | Still suspected |
|---|---|
| It follows at once (a sound truck) | stuckDiffLock, wornShackle, wornTrackRodEnd, brokenLeaf, leakingDamper |
| It lags | wornSteeringBox |

Q: Parked on the flat, put your empty hand on each road spring and look: does one corner sit low?

> Why we ask: Its springs hold each corner up the same; a broken leaf lets its corner sit low.

| Answer | Still suspected |
|---|---|
| All the same (a sound truck) | stuckDiffLock, wornShackle, wornTrackRodEnd, wornSteeringBox, leakingDamper |
| One corner low | brokenLeaf |

Q: Put your empty hand on each damper: you lean on that corner and let go.

> Why we ask: A damper stops the spring bouncing on; leaked out, the corner bounces two or three times.

| Answer | Still suspected |
|---|---|
| It settles at once (a sound truck) | stuckDiffLock, wornShackle, wornTrackRodEnd, wornSteeringBox, brokenLeaf |
| One bounces on | leakingDamper |

## Its winch won't wind

The winch lever is worked but the drum doesn't wind.

| Suspect | What the part does | How to fix |
|---|---|---|
| shearedWinchPin | The shear pin joins the PTO shaft to the winch drum, and is made to break before the drum does. |  |
| wornPtoSelector | The power take-off's selector fork engages a gear off its gearbox to drive the winch. |  |
| burntWinchSolenoid (with the winchelectric upgrade) | An electric winch's solenoid pack switches the heavy current to its motor. |  |

Q: Engine running, work the winch lever and look under it at the power take-off's shaft. Does it turn?

> Why we ask: Its winch is driven off the gearbox by the power take-off (PTO). If the shaft turns, the PTO is working and the trouble is between the shaft and the drum.

| Answer | Still suspected |
|---|---|
| It turns (a sound truck) | shearedWinchPin, burntWinchSolenoid |
| It stands still | wornPtoSelector |

Q: Work the winch lever (its engine running) and watch the drum. What does it do?

> Why we ask: The drum is the last link. Between it and the PTO shaft is a shear pin, made to break before the drum does; an electric winch has a solenoid pack instead.

| Answer | Still suspected |
|---|---|
| It turns (a sound truck) | none of these |
| It stands still | shearedWinchPin, wornPtoSelector |
| A click, then nothing | burntWinchSolenoid |

## Its winch gives under load

Winching, something gives long before the winch is pulling hard.

| Suspect | What the part does | How to fix |
|---|---|---|
| wornWinchClutch | The winch's safety clutch lets the drum slip before the winch is overloaded. |  |
| frayedWinchCable | The winch cable is steel wire rope: many fine wires laid together. |  |

Q: Pay the cable out and look along it.

> Why we ask: A winch cable is many fine wires laid together. Each broken strand puts more on the rest; a frayed cable stretches and can part.

| Answer | Still suspected |
|---|---|
| Smooth all along (a sound truck) | wornWinchClutch |
| Broken strands stand out of it | frayedWinchCable |

Q: Hook onto a post or a tree and winch hard. What gives first?

> Why we ask: A safety clutch lets the drum slip before the winch is overloaded. Worn, it slips long before the rated pull.

| Answer | Still suspected |
|---|---|
| Nothing: it pulls hard (a sound truck) | none of these |
| The drum squeals and slips round | wornWinchClutch |
| The cable stretches and pings | frayedWinchCable |

## Its crane drops or won't lift

The boom creeps down under a load, or the crane won't lift what it should.

| Suspect | What the part does | How to fix |
|---|---|---|
| leakingCraneRam (with the loadingcrane upgrade) | The crane's ram is the hydraulic cylinder that lifts its boom; its seals keep the oil in. |  |
| wornCranePump (with the loadingcrane upgrade) | The crane's hydraulic pump makes the pressure that lifts. |  |
| stuckLegValve (with the loadingcrane upgrade, with the stabiliserlegs upgrade) | The legs' control valve sends oil to the jacks that run them out and down. |  |

Q: Look at the crane's ram, along its rod.

> Why we ask: The ram is the hydraulic cylinder that lifts the boom. Its seals keep the oil in; when they leak, oil wets the rod and the boom can't hold.

| Answer | Still suspected |
|---|---|
| Dry (a sound truck) | wornCranePump, stuckLegValve |
| Wet with oil | leakingCraneRam |

Q: Hang a load on the hook, stop, and watch the hook for a minute.

> Why we ask: With the valve shut, the oil trapped in the ram holds the boom. If it creeps down, oil is getting past the ram's seals.

| Answer | Still suspected |
|---|---|
| It holds still (a sound truck) | wornCranePump, stuckLegValve |
| It creeps down | leakingCraneRam |

Q: Hang the heaviest load the crane is meant for on the hook, the jib well out and its legs down if it has them. Does it lift it?

> Why we ask: The pump makes the pressure that lifts. A worn pump whines and can't make enough; without its legs down it also lifts less.

| Answer | Still suspected |
|---|---|
| It lifts it (a sound truck) | leakingCraneRam |
| It whines and stalls | wornCranePump, stuckLegValve |

Q: Take the crane's remote from its cradle and watch its legs.

> Why we ask: The legs are worked by their own control valve. If it sticks, they stay up and the crane gets none of their help.

| Answer | Still suspected |
|---|---|
| They run out and come down (a sound truck) | leakingCraneRam, wornCranePump |
| They don't move | stuckLegValve |

## A clunk at the coupling

A clunk from the trailer's coupling at every pull away and stop.

| Suspect | What the part does | How to fix |
|---|---|---|
| wornTowEye | The towing eye on its drawbar takes the tug's pin; its bush wears with every pull. |  |

Q: Coupled up, rock the drawbar back and forth on its pin.

> Why we ask: The towing eye's bush wears oval: the bar then has play, and it clunks every time the pull changes.

| Answer | Still suspected |
|---|---|
| No play (a sound truck) | none of these |
| It clunks back and forth | wornTowEye |

## Its lamps don't light

The trailer's lamps stay dark whatever its tug's switches do.

| Suspect | What the part does | How to fix |
|---|---|---|
| corrodedTrailerPlug | The seven-pin plug carries its tug's lamp feeds to its lamps. |  |

Q: Pull its lighting plug out and look at its pins.

> Why we ask: The plug carries its tug's lamp feeds to it. Water gets in and the brass pins corrode green; nothing gets through.

| Answer | Still suspected |
|---|---|
| Bright brass (a sound truck) | none of these |
| Crusted green | corrodedTrailerPlug |

## Its air kit is weak

The air horns are weak and slow to blow.

| Suspect | What the part does | How to fix |
|---|---|---|
| leakingAirLine (with the compressor upgrade) | The compressor's air goes to its tank through a palm coupling on a rubber line. |  |

Q: With its engine running, listen at the compressor and along its air line.

> Why we ask: Its compressor fills an air tank. A split coupling lets the air out as fast as it comes, so nothing on the air ever gets enough.

| Answer | Still suspected |
|---|---|
| Quiet (a sound truck) | none of these |
| A hiss at the palm coupling | leakingAirLine |

## Its added lamps are dark

Lamps bolted on as an upgrade stay dark, though its own lamps work.

| Suspect | What the part does | How to fix |
|---|---|---|
| blownKitFuse (with the spotlamps upgrade) | Each lamp kit has its own in-line fuse on its feed. |  |

Q: Look at the dark lamp kit's in-line fuse holder.

> Why we ask: Each lamp kit has its own fuse on its feed, so a fault in it can't take its own lamps out.

| Answer | Still suspected |
|---|---|
| Glass clear, wire whole (a sound truck) | none of these |
| Glass blackened | blownKitFuse |

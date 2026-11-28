# The cabs: where the controls and dials are

The owner, 16 November 2026: "a study on the positioning of instruments and controls inside each of the cabins ... make sure there's no buttons which overlap with other things and that you can see everything and everything is reachable, bearing in mind that the VR player will also try to grab controls."

**Status:** the owner's answer, 16 Nov 2026: "go ahead with all eight, stop knob on the driver's side". **All eight are done (change set 85)**: see "After the fixes" at the end.

## How it was measured

Every control and dial in every cab was measured in the running game, in headless Chromium, by the game's own rules. Six vehicles, four cabs: the Surveyor and the Carrier stand on the Ranger's cab (with the AIR lever and the tyre gauge added); the Drover, the Scout and the Wayfarer have their own. For each control:

- **Overlap:** every pair of levers was swung through all its settings (every notch, every gear) and the knobs' sizes compared.
- **VR, the right control:** a hand anywhere within 3 cm of the control's handle; which control does the game give it? (It gives the nearest within 13 cm for a lever, 9 cm for a switch.)
- **Desktop, the reticle:** from the driver's eyes, aimed at the handle and at the middle of the control: does it reach this control or another first?
- **Sight:** from the driver's eyes (the game's `driverEye`, where the seat puts you in VR and on desktop), is it hidden by anything?
- **Reach:** from a seated driver's shoulder (26 cm below and 19 cm either side of the eyes, 7 cm back), how far the hand must go to be within the game's tolerance of it. A seated adult reaches about 0.65 m with a straight arm; leaning forward off the back of the seat adds about 0.25 m.
- **Dials:** from the driver's eyes, the middle of each dial and four points round it: hidden or not, how far below straight ahead, and how big it looks.

What was not checked: comfort, and real arms (that is the owner in the headset); the passenger's view.

## What is fine

- **No control is taken by the wrong one** where a hand holds it, in any cab, but one (the Wayfarer's starter, below).
- The steering wheel, the gear stick, the handbrake (bar one cab's), and the range, drive and diff levers are all within a straight arm.
- Every door's inside handle is within easy reach.
- The Drover's and the Scout's dials can all be seen whole.
- Desktop: every switch also has a key (U lamps, M master, E starter, Z / X winch, [ ] hand throttle), so nothing below stops play on desktop; it stops it being done by hand.

## What is wrong, by cab

**Reach** is how far the hand must go beyond a straight arm's 0.65 m: "lean" is up to about 0.9 m (lean forward off the seat back); "out of reach" is beyond (stand up, or lean over the passenger seat).

### The Ranger's cab (the Ranger, the Surveyor, the Carrier)

| | what | why it matters |
|---|---|---|
| 1 | **The stop knob is out of the driver's reach**: on the passenger's side of the dash, 1.03 m | VR: to stop her (and to end the game at the far gate) you must lean right across the cab |
| 2 | **The lamps switch is behind the wheel's rim** from the driver's eyes | you cannot see it to reach for it |
| 3 | **The starter is half behind the rim, and its START plate runs into the MASTER plate** | the two words read as one |
| 4 | **The handbrake is behind you**: beside the seat, 46 cm behind the eyes, hidden by the seat | VR: found by feel only; desktop: you must look round and down |
| 5 | **The rev counter is half behind the rim** (3 of its 5 test points hidden) | the needle can be hidden at some revs |
| 6 | Surveyor and Carrier: **the AIR lever's plate is half behind the yellow range lever** | |
| | the dash switches (master, lamps, starter), the hand throttle and the winch lever: 0.74 to 0.79 m; the diff lever 0.65; the AIR lever 0.77 | a lean forward: fair for an old truck |

### The Wetherby Drover

| | what | |
|---|---|---|
| 1 | **The starter (1.10 m) and the stop knob (1.20 m) are out of the driver's reach**, on the right of the binnacle | VR: you lean right across the cab to start or stop her |
| 2 | **The lamps switch is behind the rim**, and on desktop **the reticle hits the wheel first**: it cannot be clicked from the seat | |
| 3 | **The MASTER and LAMPS plates run together** | |
| | master, hand throttle, winch, AIR: 0.72 to 0.79 m | a lean |

### The Lochaber Scout

| | what | |
|---|---|---|
| 1 | **The gear stick runs into the hand-throttle knob in reverse (3.7 cm into it) and into the winch lever in third (2.8 cm)**; from the seat the orange hand-throttle knob is right behind the gear knob | a real overlap: in VR a hand on the gear knob is beside two other knobs |
| 2 | **The starter (0.90 m) and the stop knob (0.96 m) are out of the driver's reach**, on the passenger's side of the dash | |
| 3 | **The lamps switch is behind the rim**, and on desktop the reticle hits the wheel first | |
| 4 | The hand throttle is half behind the rim; the winch lever half behind the gear knob (desktop: clickable only at one of its two test points) | |
| 5 | **The HANDBRAKE and RANGE plates overlap** on the floor | |
| 6 | The range, drive and diff knobs are only 1.6 to 2.5 cm apart (8 cm between handles) | tight for a VR hand: a hand 4 cm off may take the neighbour |

### The Kintail Wayfarer

| | what | |
|---|---|---|
| 1 | **The gear stick comes within 1.5 cm of the hand-throttle knob in reverse and 1 cm of the winch lever in third**; from the seat the hand throttle is right behind the gear knob | nearly the Scout's overlap |
| 2 | **The starter sits 6 cm from the hand throttle**: a VR hand at the starter is given the hand throttle a third of the time; **and the starter is behind the rim** | |
| 3 | **The hand throttle is behind the rim**: on desktop the reticle hits the wheel first, from both test points | |
| 4 | **The water gauge is wholly behind the rim**; the rev counter's edge is under the binnacle's hood | you cannot read her temperature from the seat |
| 5 | **The lamps switch is behind the rim**, and on desktop the reticle hits the wheel first | |
| 6 | **The stop knob is out of reach** (1.06 m), on the passenger's side | |
| 7 | The range, drive and diff knobs 1.6 to 2.5 cm apart, as the Scout's | |

### The dials' size

All dials are 0.9 to 1.3 m from the eyes and 28 to 54 degrees below straight ahead (a glance down, as in a real cab). The small dials look 4 to 6 degrees across in the big trucks and 3.4 to 4.4 in the two cars, the tyre gauge about 4: about 85 to 150 of the headset's pixels across. Readable, the cars' only just; not a fault.

## The fixes proposed

Each is a number in the cab's works (`view/truck/works.ts`, the Ranger's in `view/truck/layout.ts`) or a plate's place; the study is then run again to show each is cleared, and the pictures retaken.

1. **The engine stop within the driver's reach in every cab**: on the driver's side of the dials (Ranger's cab, Scout, Wayfarer), or beside the binnacle's left edge (Drover). (On the old trucks it was often on the driver's side, near the starter.)
2. **The Drover's and the Scout's starter beside the driver's other switches**, within reach and clear of the rim.
3. **The lamps switch out from behind the rim** in every cab: beside the master switch, outboard, or on the dial panel to the right of the wheel, wherever the study shows it seen and reached.
4. **Scout and Wayfarer: the hand throttle and the winch lever moved out of the gear stick's sweep** (to the right, clear of the gear knob in every gear, and out from behind the rim), and the Wayfarer's starter away from the hand throttle.
5. **The Wayfarer's dials rearranged in her binnacle** so the water gauge is not behind the rim (the binnacle is in front of the driver; the rim crosses its lower left).
6. **The Ranger's cab: the handbrake brought forward** about 25 cm, to beside the driver's thigh, where it can be seen; **the rev counter moved** clear of the rim (or the dial row moved right).
7. **The name plates** spaced so none touch: MASTER / START (Ranger's cab), MASTER / LAMPS (Drover), HANDBRAKE / RANGE (Scout), and the AIR plate clear of the range lever.
8. **The cars' range, drive and diff levers** 2 cm further apart (10 cm between handles).

## Questions for the owner

1. **Go ahead with all eight**, or are any of these quirks to keep (the stop knob on the passenger's side, the handbrake behind the hip)?
2. **The stop knob**: on the old trucks it was a pull knob near the driver. Keep it a pull knob, on the driver's side?

## After the fixes (change set 85)

The study was run again after each change until it flagged nothing. As built:

| | left of the wheel | right of the wheel |
|---|---|---|
| Ranger's cab (Ranger, Surveyor, Carrier) | MASTER over START | STOP and LAMPS under the dials; the rev counter at the dials' right end, the TYRES gauge under it, the gear plate beside it; the winch lever 14 cm further right |
| Drover | MASTER over START | STOP and LAMPS under the binnacle; the winch lever 15 cm further right |
| Scout | MASTER (raised clear of the rim) | one row along the dash's foot: STOP, START, the hand throttle, LAMPS, the winch lever; the levers on a shelf hung from the dash; the gear stick 8 cm further back |
| Wayfarer | MASTER over LAMPS | one row: STOP, START, the hand throttle, the winch lever; the water gauge beside the volts and fuel; the gear stick 11 cm further back |

Also: the Ranger's cab's handbrake 25 cm further forward (its ratchet with it); the AIR lever's plate in front of it; the Scout's and Wayfarer's handbrake plate on its other side, and their drive levers 10 cm apart.

What the study shows now: **no lever clashes** (closest, the cars' range and drive knobs, 3.6 cm apart, from 1.6); **no plates touch**; **every control is given to the hand that is on it** at all 27 test points round its handle; **the desktop reticle reaches every control first**; **every control and every dial is seen whole from the driver's eyes**, but the Ranger's cab's handbrake, whose handle is seen and whose foot is under the seat's edge. Reach, beyond the game's tolerance, from a seated driver's shoulder: the wheel, gear stick, handbrake and range lever easy (0.26 to 0.52 m); the drive and diff levers a stretch (to 0.69); every dash switch, the hand throttle, the winch lever and the AIR lever a lean forward (0.68 to 0.84). Nothing is out of reach (it was: 0.9 to 1.2 m for the stop knob in every cab, and the Drover's and Scout's starter).

Not checked: comfort and real arms in the headset; the passenger's seat.

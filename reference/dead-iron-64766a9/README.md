# Dead Iron

Find a dead truck, work out why it won't start, fix it by hand, start it, and drive it out through the mud. A browser game for the Meta Quest 3 (VR, no install) and for desktop with mouse and keys.

**Play:** https://tartanski-cpu.github.io/Dead-Iron/ (open it in the Quest's browser and press **Enter VR**, or in a desktop browser).

**Where it has got to: the whole loop, on an estate made from a number.** One seven-tonne 4x4 truck that won't start, for one of three reasons you aren't told, in a yard on three kilometres of hill country that the game works out from an estate number: a different place for every number, the same place every time for the same one. Find the fault and fix it with your hands and a few tools, start her, and drive the hill track: a climb, a soft stretch, a bog, and trees to winch from. Off the tracks the slopes are firm and the dips are bog. **The ground remembers:** ruts stay where you made them, a second pass in them is easier (except in bog, which only churns), old ruts pull at the steering, and deep ones can ground her axles on the ridge between. Near you the ruts are real shapes in the ground, with mud pushed up beside them and, in bog, water lying in them. In a shared game the room's code is the estate. See [`PROGRESS.md`](PROGRESS.md).

The ground is real: Scottish Government LiDAR for Scotland (Open Government Licence v3.0, Crown copyright), with the track's line from OpenStreetMap contributors ([credits](public/CREDITS.md)). Add `?place=proving` to the address for the flat test field instead.

## The truck

A generic ex-army 4x4 cargo truck of the 1960s (an original design, no maker's badges): about 7 tonnes, a bonnet in front of the cab, a flatbed, and a slow six-cylinder diesel.

- **Each vehicle her own gearbox**, as her real kind had (H-gate: R top left, then 1 and 2, 3 and 4, 5 and 6 across to the right; the plate on the dash, or on the Scout's tunnel, shows hers): the Ranger and the Surveyor five gears, the Carrier and the Drover six, the Wayfarer and the Scout five. Flat out in top: Ranger 70 km/h, Surveyor 55, Carrier and Drover 80, Scout 109 on paper (about 97 on the flat), Wayfarer 134. And a **high / low range** lever: first gear in low range is a walking-pace crawl (about 3 km/h in the trucks), for the steep and the soft. On the estate's long climbs a loaded heavy truck is held to about 20 to 30 km/h by her engine's power, as a real one is: change down a gear when the revs sag.
- **The clutch is automatic.** It takes up the drive as you press the accelerator and lets go as you roll to a stop. But it will not save you from the wrong gear: hold your foot down while she lugs up a hill or into mud in too high a gear and the engine stalls.
- **Rear-wheel drive** normally; a lever brings in the **front axle** (four-wheel drive).
- **Open differentials:** if one wheel on an axle loses its grip it spins and the other stops driving. The **rear differential lock** makes both rear wheels turn together.
- **A front winch**, driven by the engine: more revs, faster winding. It pulls 8 tonnes; past that its safety clutch slips.
- **Starting:** battery master switch on, push the engine stop knob in (she was left with it pulled), hold the starter until she fires. From cold she smokes white, stumbles, and takes a few seconds to settle. The stop knob shuts off the fuel: pull it to stop her.
- **She is a machine, not a switch.** Her batteries, fuel, oil and cooling are real: run her without oil (a leaking sump, or the plug left out) and she overheats, scuffs her bearings and seizes for good; flat batteries click or groan, no fuel means no smoke and no start, and she is low on coolant when you find her, so watch the temperature gauge on a long pull. Smoke at the stack tells you what is going into the cylinders: white for unburnt fuel, black when she is overloaded, none when no fuel is arriving. An old, worn engine hazes grey even when warm and puffs black each time you open the accelerator; a rebuilt one idles clean. (On a PC the smoke is drawn as lit, billowing cloud; on a standalone headset as simple soft puffs.)
- **Under the bonnet:** each side of the bonnet is a panel that lifts. On her left (the driver's side) is the fuel system: injection pump with its stop lever, fuel filter with its bleed screw, lift pump with its priming lever, the dipstick. On her right: exhaust, air cleaner, generator and starter. The batteries are in the locker under the cab's back corner on her right; the fuel tank is on her left. (For now these are to look at; working on them comes with the faults.)
- **She gets muddy.** Wheelspin in soft ground cakes the tyres and throws mud up her sides, round the wheels that spun. It goes on wet and dark and dries pale; rain slowly runs it down. (On a PC the mud flies as lumps and leaves splats on the ground. Menu, Settings, "Mud on the trucks" gives the old look to compare.) Back at the barn, the **pressure washer** on the bench (the yellow lance on its hose) washes her: hold the click (VR: the trigger) and aim at the mud. Drive her through a burn or the river to wash it off: the tyres at any depth, her body as high as the water comes up her, quicker the faster she goes through.
- **Her engine is recordings of real diesels**, sped, mixed and brightened by the engine model as her revs and load change, so you can drive by ear (credits: [`public/audio/CREDITS.md`](public/audio/CREDITS.md)). Over them, each cylinder's firing is heard as its own blow: count it at idle, hear it harden when she pulls, and hear the gaps when a cylinder misses.
- **Her drum brakes squeal** as she draws up, or if you drive off with the handbrake on.
- **Her left door mirror works** (the driver's side, for backing up; being tried on the Ranger first, so the right one and the other trucks' are still plain glass). Lean toward it or away and the view shifts as a real mirror's does. It costs some frame rate: `?mirror=off` in the address turns it off.
- She has no speedometer or rev counter, like the real thing: you drive by ear. The four dials are oil pressure, coolant temperature, volts and fuel (the fuel gauge's sender has stuck, so don't trust that one).

## Mud

The ground has a softness everywhere, from hard to bog, and you can read it by eye: wet brown earth is soft, black peat is bog.

- Softer ground gives less grip, and the wheels sink into it.
- A wheel spinning in place digs itself in. Rolling on to fresh ground it climbs back out. So: low gear, steady, and don't sit there spinning.
- The tracks you leave stay behind you, and spinning wheels throw mud. Even on firm grass she leaves her tracks pressed into it, and a wheel spinning or skidding tears the turf up to the earth beneath. Keep the wheels spinning on grass anywhere (against a tree, stuck on a wet slope) and they dig themselves holes, faster when it is wet, until she is down on her axles and going nowhere: back off early (the diff lock helps), or bring planks, the shovel, the winch or another truck.
- The soft section will stop her in rear-wheel drive. The bog will stop her whatever you do: that is what the winch is for.

## The winch

1. Stop. Get out, and take the **hook** from the middle of the front bumper.
2. Carry it to a **post or a tree** ahead of her (a yellow ring shows when it will go on) and hook it on. **Any grown tree will take it**, the forest's too. There are 45 m of cable.
3. Back in the cab: set the **hand throttle** up a few notches (the winch is engine-driven), and hold the **winch lever** back to wind in (or hold **Z**, or a controller's **X**; **X** on the keys or the controller's **D-pad down** pays out: while the hook is out, the line at the foot of the screen says so). Help it with the wheels in a low gear if she is deep.
4. To unhook: slacken the cable (lever forward), take the hook off the post, carry it back to the bumper and let go there.

**From outside:** every truck has a small **WINCH box** by her winch with two buttons, **IN** and **OUT**: hold one (desktop: look at it and hold the click; VR: press it with a finger) and she winds in or pays out while you watch the line. On the Ranger, the Scout and the Wayfarer it is on the front bumper beside the fairlead; the **Carrick Surveyor's** winch pays out at her **tail**, over the sheave at the head of her jib, and its box is on her rear crossmember beside the tow hook; on the Lomond Carrier it is at the back of her deck on her left side, where you watch the load come up; the Wetherby Drover's is the HOIST pair on her crane's box, on her left side above her back wheels. The engine must be running (the winch is driven by it).

## The proving ground

You start in the yard at the south end, a few steps from the truck. A board by the gate says which way is which.

| Lane | What it is for |
|---|---|
| **A, straight on: track, mud, bog** | Firm gravel, then 60 m of soft ground, firm again, then a bog in a hollow with posts and trees beyond it for the winch, and the END gate. This is the game's drive in miniature. |
| **B, right: the hill** | 1 in 6, steepening to 1 in 3.5. For low range, and for finding out what stalls her. Park on it and try the handbrake. |
| **C, left: humps, then split grip** | Humps under alternate wheels (watch the cab wallow), then mud under the right-hand wheels only: the open differential spins one wheel and she stops. Try the differential lock. |
| **D, far right: the straight** | 340 m of hard standing for top speed and the brakes. |

## Controls

### VR (Quest Touch controllers)

| Input | Action |
|---|---|
| Left stick | Walk, the way you are facing (click it in to run) |
| Right stick left / right | Snap turn |
| **A** (right controller), on foot | **Jump** |
| Right stick **back**, held | **Crouch**; keep holding about a second and you go on down **on your back**, and stay there with the stick let go; pull back again (or jump) to get up (or crouch for real) |
| Right stick **clicked in and held**, on foot | The **laser pointer**: a red beam from your right hand; let go and the place it points at is **tagged** for everyone (again on one of your own tags: it goes). (It was A until 21 Nov 2026.) |
| Right stick forward, then let go | Teleport: aim the arc with your right hand |
| **Grip** on empty air, then pull | Move yourself (grab the world): along, or up and down |
| **Grip**, then that hand's stick forward / back | Point a finger / the other finger (your hands show it). While you hold the grip, that stick doesn't walk or turn you |
| **X**, standing by a cab door | Climb in: the driver's seat or the passenger's, by which door you are at. You are put in the seat wherever your head really is, so sit down first |
| **X**, in the seat | Get out |
| **Right stick**, in the driver's seat | Steer (hands off the wheel: lean out of the window with grab-to-move and still steer). Let go and the wheel comes back |
| **Y** | **The menu**, in the air in front of you: ask the old mechanic, call the yard, settings, the controls, debug. Push a line with your right hand, or (on foot) point at it and pull the trigger. Y again shuts it. (The wrist no longer opens it.) With the engineer's readout on (menu, Debug), the frame rate shows on your left wrist when you are on foot. |
| **Pointing** | When a free hand points at the menu, the barn's board or a plan board, a thin red laser shows where, with a dot; point and pull the trigger to pick (the menu's Settings turns it off). |
| **B**, on foot | Put away what your right hand holds (else the left's): into your pack, a backpack tool into the backpack |
| **A**, in the driving seat | **Handbrake** on / off |
| **Grip** with your hand on the wheel, a lever or the gear stick | Take hold of it; it follows your hand. Both hands can hold the wheel |
| **Trigger** with your hand on a switch or button | Press it (hold the trigger on the starter button) |
| **Point** at a switch, button or bonnet panel, then **trigger** | Press it from up to 1.5 m away: a thin blue beam shows what you are pointing at. In the seat it only works standing still or crawling, and only if that trigger was let go when you pointed (the triggers are also your pedals) |
| **Right trigger** / **left trigger**, in the seat | Accelerator / foot brake |
| **Grip** on empty air, in the seat | Shift yourself in the cab if a control is out of reach |
| Left stick click, in the seat | Re-centre yourself on the seat |
| **Grip** or **trigger** on the winch hook | Take it, any truck's: also the one hooked on to a casualty, to take it off her (the trigger leaves your grip free for climbing). Carried while that button is held. Let go by a post or tree to hook on; by the bumper to stow it (a crane's hook: under the jib's head, and it hangs there); anywhere else to put it down |
| **Trigger** or **grip** with your hand on a bonnet side panel's handle | Lift it; again, and that half of the bonnet's top folds up with it about the centre hinge (the Ranger, Surveyor and Carrier: a two-hinged bonnet); again (on the panel or on the raised half), down and shut |

### Desktop

Click the view to capture the mouse; Esc frees it. **F1** lists the keys for where you are (on foot or in the seat). **N** opens **the menu**: ask the old mechanic, call the yard (back to the yard, a truck sent out, the forecast, the jobs), **settings** (your view, sound, engines' loudness, quality from the next start), the controls, and **debug** (the engineer's readout, the frame-rate check, the clock three hours on, go to a truck in trouble, the free-fly camera). Move the mouse to a line and click, or press its number. **Sound:** besides the engine, you hear the ground under her tyres (stones crunching one by one on gravel, the tread's hum on a hard road, grass brushing), her springs and body over bumps and landings, the leaf springs squeaking and the frame groaning as she works slowly over rough ground (real recordings of old metal: higher in a small truck, lower in a heavy one, worse the older she is and the harder the spring is pressed: a new or restored truck hardly creaks at all), a metal bang with a rattle after when she slams into her bump stops or lands off a ledge (and whatever she carries jumping about in the back), a panel or part put back without all its bolts in rattling and clunking as you drive (so you know you left it loose), the tyres letting go when you slide, and the hand tools (grinder, welder, wire brush, spray, panel hammer, spanner, ratchet, foot pump) as real recordings; in the cab with the doors shut it comes to you duller, more as a rumble through the truck. The world has its wind and gusts, the trees in it, burns, tarns and the sea, and birds (an owl at night), by the weather, the hour and the country.

**Your own keys:** N, Settings, **Your keys…** lists every key; click one and press the key you want (a key already used in the same place swaps over; Reset all puts them back). Kept in this browser.

The keys were made more standard on 22 Nov 2026 (as the popular walking and truck games have them): **E** uses, **F** gets in and out, **M** the map, **V** the view; in the seat **Shift / C** the gears, **R** the range, **L** the lamps, **I** the master switch, **O** the stop knob, **U / Y** the AIR lever. (Not Ctrl for gear down, as truck games have it: in a browser Ctrl+W, with W held, closes the tab.)

**What you carry, and the hot bar.** Everything has a size and a weight. Besides the backpack's tools you have a **backpack** that takes small and medium things up to **15 kg** (starting spray, a can of engine oil, rebuild kits, track links). **Large things** (a jerry can, a water can, the booster pack, the batteries, the jack, the welder) are carried in your hands only, and nothing you carry slows you. Put one away and it goes back on the shelves in the barn, or is set down at your feet anywhere else. The hot bar is your **belt**: tools and small things only. **Tab** shows it all as pictures, with the backpack's weight. Put a thing away (**Q**; VR: let go of it behind your head) and it goes into your pack, not back on the shelves. Along the bottom is the **hot bar**, in the keyboard's order: **1** empties your hands, **4** is the drone, and the keys **2 3 5 6 7 8 9 0** each hold one thing, at first the tools in their old order; a key takes its thing in hand, or puts it away. **Tab** shows everything you carry and lets go of the mouse: **click** a thing to take it (the panel shuts and the mouse is back on the view), or point at one and press a hot bar key to put it on that key. **W / S**, the wheel and **Enter** work too; a click on the world outside the panel shuts it. The controller's **LB / RB** and the mouse wheel step along the hot bar. VR: reach behind your head for the tools' ring; your pack's things are in a second row under it. A thing let go (or clicked) anywhere on a truck's lockers or bed goes into her first free locker place, door open or shut.

| Input | Action |
|---|---|
| Mouse | Look (in a cab, the view stays where you leave it while she stands; once she moves it eases slowly back to straight ahead) |
| **T** on foot (or the middle mouse button) | **Tag** what the ring in the middle is on, for everyone to see (again on one of your own tags: it goes). A controller: the left stick's click. A touchscreen: **Tag**. (The controller's D-pad left is the map.) |
| **G** on foot | **The plan board**: rolled out on the bonnet (or wing, or roof) you look at, or on the ground there, (the **photo is your drone's**: take one looking straight down over the site). Click the sheet to **lean over it** and draw with the mouse (a finger on a touchscreen): **1 to 4** the pens, **Shift** held as you start a straight line (its length shows: a cable's run), **Z** undo your last line, **Esc** to stand up. G again by it rolls it up. Also on the menu (N). |
| **← / →** on foot | **Teleport** into the previous / next free seat, round the trucks (the same ring as the controller's D-pad left and right, under *Xbox controller*) |
| W A S D, Shift, C | Walk, run, crouch (C once to crouch, again to stand; the menu's Settings can make it a hold) |
| **Z** | **Lie down on your back** (creeper-style: look any way, up under her too, and shuffle about slowly; slide under a truck for the sump and the oil filter). Z again, Space or C gets you up, but not under her. A controller: LB + the right stick's click; the touchscreen: Lie down |
| **Space** on foot | **Jump**. Facing a truck's front wing or her bed, close to it, you land up on it; walk off the edge to get down |
| **E** | Use what you look at, as the left click (hold to pour) |
| **F** by the cab | Climb in (in the seat: get out) |
| **Middle mouse button** | Tag what you look at, as T |
| **Left click** on a thing | **Pick it up**: a can or tool on the bench, the gear on the shelves, a plank, the shovel, a strap, a rope, a part off a truck, the winch hook. Your arm reaches to it and it stays in your hand |
| **Left click**, carrying | **Use it where you look**: pour a can into an open filler (hold), spray, dig with the shovel; or put it where you look: on the truck (her ring), in her locker or bed, round a tree (the strap), the hook on a post, tree or towing eye, the plank on its pale outline, the jack under an axle. **Looking at the ground, it puts it down there**, anywhere: it stays until someone picks it up (forget it, and it is still there). Your own tools stay on your belt (Q puts them away) |
| **Q** | **Put away** what you carry: a tool on your belt, a small supply into your pack; what will not pack (equipment such as the jack or the welder, parts, big cans) into the stores of the truck beside you, else back on the shelves in the barn, else at your feet; a piece of recovery kit back on the truck beside you (else at your feet), a part down in front of you; the hook down. With your hand on a part of the truck (the priming lever, a cap), on foot or in the cab: let go of it |
| **1, 2, 3, 5, 6** | Multimeter, spanner, penetrating oil, foot pump, screwdriver (the same key puts it away; 4 is the drone) |
| **Click a bonnet side panel** | Lift it. Click it again: that half of the bonnet's top folds up with it about the centre hinge, and the engine lies open from above (the Ranger, Surveyor and Carrier). Click the raised half: down and shut |
| **N** | The menu (above) |
| **H** | Ask the old mechanic (also on the menu) |
| **In the cab** | |
| W / S | Accelerator / foot brake |
| A / D | Steer (the wheel eases back when you let go) |
| I | Battery master switch ("ignition") |
| E (hold) | Starter |
| O | Engine stop knob ("off") |
| Shift / C | Next gear up / down (R, N, 1, 2, 3, 4...) |
| R | High / low range (in neutral, or stopped) |
| L | Headlamps |
| P | Work lights (the big trucks) |
| U / Y | A big truck's AIR lever: tyres up / down |
| F | Get out (Q only lets go of a control) |
| T | Four-wheel drive |
| K | Rear differential lock |
| Space | Handbrake |
| [ / ] | Hand throttle down / up |
| Z / X (hold) | Winch in / out |
| Tab | Look ahead again |
| **Left click on a control** | A switch is pressed. A lever, the gear stick or the wheel: your hand shoots out on a stretchy arm and stays on it. Then **the mouse works it** (the wheel left and right, a lever forward and back), and so do W A S D. Click another lever and the hand moves to it; click the one you hold again (or Q) to let go |
| **Right button (hold)** | Look round while your hand stays on what it holds. It never drops what you carry |
| F3 | The engineer's readout |
| M | The paper map in hand to read, or put away (it is on the hot bar as **M Map**, and in the Tab list) |
| V | Your view: your own eyes, or from behind |
| B (hold) | Talk on the handheld radio (voice chat on) |
| G (hold), in the seat | Lean out of the driver's window to see the front wheel |

**Outside views with a controller:** in the driver's seat, **View** cycles the view: the cab, from behind, round her (right stick swings the camera), a fly-past, and back to the cab. (V on the keyboard in the seat: the cab or from behind.) The view from behind on foot is kept apart from the seat's, so getting in always puts you in the cab. Hold the right stick in and pull RT / LT to zoom; round her you can also hold the right stick in and push it up or down to zoom (so your feet stay on the pedals), or use the mouse wheel. Round her, the right stick pushed up looks up, as in the cab. The lamps and other switches are worked by looking at them and pressing A.

**On a touchscreen (an iPad):** touch the picture and the controls appear. Drag to look; tap a thing to turn to it and use it (press and hold to keep hold: the starter, pouring); a stick under the left thumb walks and steers; buttons for the rest, with two pedals in the seat. Help lists them.

**Stuck on your own?** Hold **Backspace** for two seconds (a controller: View and Menu together; VR: both sticks pressed in; a touchscreen: the To yard button). In the driving seat your truck is stood back on her place in the yard with you in her; on foot you are put back by the shed. The wrecks have to be got home the hard way.

## Picture quality

The game picks how much to draw by the device: **Light** on a Quest or a tablet, **High** on a PC (further view, more trees, finer ground). Change it on the first page under "Picture quality". It only changes the picture: players on either share the same game.

## The inspection pit

The barn's bay next to the engine crane's has a **pit** down its middle, edged in yellow. Drive a truck in over it, lined up, nose out: her wheels run either side of it (go in crooked and a wheel drops in). Walk down the **steps** at its back end and stand under her to work on her underside; its walls keep you in until you walk back up the steps.

## Planning together: the map table

In the barn, in front of where you start, stands **the map table**: the whole map, printed as the paper map is. **Everyone draws on it** with the plan board's four pens: in VR touch the map with the controller's tip (or point at it) and hold the trigger; on desktop look at it and click to lean over it, then draw with the mouse (**Shift** held for a straight line, **1 to 4** the pens, **Z** undo your last line, **Esc** to stand up). Everyone's dot and the trucks you know of move on it as they go. The **rumours** you have heard show as numbered rings (amber: a truck worth restoring; blue: one to strip for parts), or a wedge when the tip gave a direction, and a green cross once she is found.

**Draw the way you mean to go and lift the pen**: it is measured on the real ground, on the card at the table's far edge (and beside the map on desktop): how far over the ground, the climb and drop, the steepest pitch (the red triangle on the map), the fords (blue dots) and how much is soft or off the tracks. Then each truck there is gets a grade for it, easy to extreme, and what makes it so. **NEXT LINE** (desktop **N**) measures another line on the table.

**Zoom in and move about** (desktop, leaning over it): the **mouse wheel** or **+** and **-** zoom where the pointer is, up to twelve times; drag with the **right button** (or the middle one, or two fingers on a touchscreen) or use the **arrow keys** to move about; **0** or **Whole map** shows the whole sheet again. Closer in, the part you are looking at is printed again from the ground itself, with contours every 10, 5 or 2 m, so the real survey's banks, ruts and gullies show; a scale bar in the corner gives the distance. The plan board zooms the same way (its drone photo only grows).

**The GPS on the dash.** In every cab, where the paper map was, there is an old navigation GPS: a grey-green screen with the map turning under her arrow (the way she points is always up), zooming out as she goes faster. It shows the way you have come as a dotted trail, **the routes drawn on the map table as dashed lines to follow**, the rumours you have heard as dotted rings, and along its top her speed, compass heading and height. The paper map is still in your hand (P) and on the barn wall.

## Planning a recovery: your map, rolled out

**Your map is one thing, and what it does depends on where you are.** In a seat it is the small map only: desktop **M** holds it up; in VR reach behind your head and grip, and it is in your hand to read (let go and it is put away). **On foot it is also your table.** With the map in your hand (desktop **M**; VR the backpack's ring, after the drone), look down at the ground or a bonnet near you (VR: point the hand holding it there): a pale sheet shows where it will lie. **Click** (VR: **the trigger**) and it rolls out there as your own map table: the whole place, the rumours, everyone's lines, and the newest line measured and graded for each truck, as on the barn's table. On the ground it stands on folding legs; on a bonnet it lies flat and is smaller. Draw on it as on the barn's table (below); its buttons are the four pens, undo, clear, **NEXT LINE** and **ROLL UP**. Take the map in hand again by it (or press **G**, or the menu's **Roll up your map**) and it rolls up, its lines kept. **G** and the menu's **Roll out your map** still roll it out where you look.

*The drone photo below is not on the rolled-out map yet: it comes back as the table's PHOTO side in the next piece.*

### The plan board (before the map was rolled out)

At a wreck, roll out your **plan board**. It lies on the surface you are looking at: a truck's bonnet, a wing, a roof, or the ground. On the ground it stands on folding legs at table height. **Its photo is your drone's**: fly the drone over the site, tilt its camera all the way down, and take a photo (desktop: the left button or N; VR: the right trigger). Looking down (within 40 degrees of straight down is enough) the photo comes onto the plan board (yours if it is out, else the nearest one out near the site; with none out, it waits for yours). Fly higher for a wider view. **Every drone photo is in the game only, never saved to your device:** it hangs on the **photo wall** in the barn (high on the back wall, right of the map), the newest six, for everyone in the game to see. Until then the sheet is plain paper with the grid. It has a 10 m grid, a scale and north. It is **set to the ground**: its north is the world's north, so the tree on the sheet lines up with the tree over there. Over the photo, **live marks**: every truck as her outline (the pale wedge is her nose) and every player as a dot in their colour, moving as they move.

Everyone in the game can draw on it, and everyone sees every line as it is drawn. **VR:** touch the sheet with the controller's tip (or point at it from up to 2.5 m) and hold the trigger to draw; the buttons along its foot are the four pens, undo (your own last line), clear and (yours only) roll up. **Desktop:** look at the sheet and click to lean over it; the mouse draws, **Shift** held as you start makes a straight line with its length in metres, **1 to 4** the pens, **Z** undo, **Esc** to stand up again. The lines are drawn on the ground they mean, not the paper: a new photo from higher or lower keeps them where they were. Only one board each; rolled up, it keeps its lines for next time.

## Playing together

One of you presses **Host a game** on the first page and reads out the five-figure room code at the top of their screen; the others type it and press **Join**. Headsets and desktops mix. The host can switch to another window or tab, or minimise the game: the shared game carries on for the others (the host's own screen and sound stop until it is back in front). There are three trucks in the yard, each with her own fault, and one bench of supplies between you; each of you has a full set of backpack tools of your own, so you can all use a spanner at once. You see the tools in each other's hands (a desktop player's out in front of them). The **laser pointer** (VR: hold A; desktop: T) tags a place for everyone, in your own colour, for two minutes: three each at a time.

## The estate

Every estate has a gorge and a few of: a peak, a table mountain with cliffs, a crater with a tarn in it, a stepped hillside. They are named on the map. The hill track goes on from the far gate to the highest ground, and another track comes down a different way, so the drive is a round. Beyond the far gate the track has rockfalls to thread, washed-out stretches, ditches and mires on it, each marked on the map.

**Old ways.** Off the built tracks run side trails: two wheel marks with grass between them, over the ground as it lies, steeper and rougher than the tracks, fording the burns where they meet them. Some go out to somewhere (up a landform, to a cairn on a high top, to a shieling's ruin by a burn); some cut across the neck of a long loop of track ("rough way" on the map). They are dashed on the map.

**Water.** Drive through a burn and the wheels throw it up and you hear it; hit it fast and it crashes. It washes the mud off the tyres. On a PC (the High quality setting) the water is drawn in full: the burns and tarns ripple, run downstream and show the sky, glinting in the sun; a truck going through pushes up a **bow wave** that stands as high as her speed makes it (the same wave that can reach her air intake), breaking white at its crest and running back down her sides; her wheels throw sprays of drops and fine mist; foam spreads behind her and drifts off downstream, and drops falling back leave rings. On a Quest it is drawn as before.

## Countries

A track's bumps show: ground that rises ahead of you is drawn a little lighter and ground that falls away darker, and a hollow darker than a crest, so a water bar or a hole can be seen before you are in it.

In the snow country a track is two packed wheel marks in white: the snow hides its gravel but for ragged patches.

Choose the kind of country on the first page (in a shared game the host's choice goes with the room code):
- **Forest hills**: plantations in blocks, mud.
- **Open moorland**: high, bare and wet; hardly a tree; deep black PEAT in the flats and hollows, which a wheel sinks into and lets go of once churned; mires on the hill track; earth tracks.
- **River valley**: a broad green valley with a big river (about twenty metres across and a metre and a half deep), wide silt flats either side that go soft in rain, woods on the lower slopes, more bridges.
- **Old quarry**: grey rock country: benches cut into the hills, flooded pits, rock everywhere, rockfalls on the tracks; firm ground with good grip; pale gravel tracks.
- **Old training area**: an abandoned military base: a concrete apron beside a track with its huts and a mast ("The old camp" on the map), fir plantations, tank ditches across the tracks.
- **Coastal strip**: low hills down to the sea along the estate's east side, where the river runs out; a sandy shore (SAND: she rolls on it but it drags, and a spinning wheel digs itself in fast); tracks run out over the sands as causeways; deep water in the sea, so mind your air intake.
- **Snowy mountain**: higher, slippery, snow that the truck sinks in and packs into ruts, deep drifts in the hollows.
- **Compact glen (test map)**: Glen Luath, a small estate (under a kilometre and a half across) made to be driven slowly: a river in a wooded gorge, a side glen, a tarn, and three trucks to recover. Three kinds of way, and the paper map shows which is which: the **estate road** (gravel, gentle, bridges: the long way, for lorries and trailers), **truck tracks** (earth, steeper, fords, a rough pitch now and then) and the **scouts' lines** (dashed: two wheel marks through the trees, steep, with ledges, holes, roots and slabs shaped every half metre, and gaps between boulders only a small truck fits through). The lines are the short way to go and look at a wreck; getting her home is by the tracks and the road.
- **Saddell, Kintyre (real ground, pilot)**: a real place, three kilometres of hill and forest above the Kilbrannan Sound, from Scotland's laser survey. Where the real ground is rough it is shaped every half metre: the plantation's furrows and drains, the ditches and banks beside the tracks. A barn by the forest road is your base. No wreck is marked on its map: you hear of them on the radio (below).
- **Alpine Loop, Colorado (real ground)**: the first overlanding place, from the US laser survey: the Engineer Pass road in the San Juan Mountains, from the old mining town of Animas Forks (3,400 m) up to the pass at 3,930 m, with the mine tracks round Mineral Point and the Engineer Mountain trail. Where the ground is rough it is shaped every metre. A barn at Animas Forks is your base; as at Saddell, no wreck is marked on its map: you hear of them on the radio.
- **Rubicon Trail, California (real ground)**: the most famous rock trail of all, from the US laser survey: 17 km of the Rubicon from Ellis Creek over the granite to Rubicon Springs and up Cadillac Hill, in open pine woods. The first few kilometres are easy; then the granite slabs begin, and a truck as she comes from the yard will ground on them: pick your line, winch, lay planks. Mule deer and black bears in the woods. Wrecks are heard of on the radio.
- **Yungas Road, Bolivia (real ground)**: the top 11 km of the old "death road" from Chuspipata, a ledge cut into the wall of a valley a thousand metres deep, down into the cloud forest. Drive it slowly, in low gear. Llamas by the start, condors overhead. (Bolivia has no laser survey: its ground is from a 30 m satellite model, so the valley is real but small bumps are not.)
- **Trial ground (test map)**: not an estate but a grassy quarry with three **trial sections** side by side, as at a truck trial: easier, harder and hardest, west to east. Each is a winding gravel course of numbered gates (yellow and black beams, solid posts) over things a truck has to be driven through with care: holes under one wheel and then the other (the axle twister), rock ledges, logs, a rock garden, a steep earth mound, a side slope, mud and a ditch. Its ground is shaped every half metre (an estate's every two and a half), so a hole is the size of a wheel. Low range, all wheels driven, the diff lock in, and slowly. You start with a Ranger; add `&with=scout` to the address for a Scout beside her.
- **Long route (test map)**: not an estate but one long drive: about 10.5 km up a glen, over a pass and down the next glen to the last wreck, folded into the same three kilometres. The glen's sides are too steep to leave by, and six **gates** stand across it, each with two ways through and none round: a forest bog or a ford; a river crossing with a long shallow line (the depth posts) and a short deep one; rock steps or a longer bog; a washed-out gully, straight down and up or the long way round; a peat bog or rock steps near the pass; an off-camber ledge above the river or a deeper ford. They get harder as you go. Three side tracks lead off: a dead end with a wreck that is quickly mended, a short cut over the ridge by a stair of rock steps, and one across a ford too deep for the smallest truck, to an old depot. A first test of a longer kind of game: tell us which way you went at each gate.
- **By the estate number**: the number chooses the country (each number the next country in turn), and some numbers mix a second country's ground in ("Open moorland, with forest hills ground").

Snow is slippery but it is not a bog: in four-wheel drive and low range, with a light foot, she keeps going. Stamp on it and the wheels spin and dig; the drifts in the hollows are deep.

## Word on the radio (real places)

On a real place nobody tells you where the wrecks are. Five lie out there each game, somewhere new every time: three nearly whole, worth bringing home, and two old wrecks worth only their parts. Open the menu (N, or Y in VR) and pick **The radio**, then **Listen in**: in the barn, or sitting in any cab. Someone on the radio says what they have heard ("an old Ranger in among the trees, west of the barn, about 1.75 km off, well up the hill"), and it is pencilled on your maps as a wedge from the barn. Two tips at most are out at once: find one and the radio will have another. A wreck is found when you get near her (you may come on one by chance, too), the estate pays for the find, the map gets a cross, and she joins the trucks to bring home. The plain wedge is all you get: read the contours, plan the way, and go.

## The drone

A small camera drone lives in your backpack, for scouting the track ahead, finding the other truck and taking pictures. You fly it from its own camera; your body stays where it stood.

| | Desktop | VR |
|---|---|---|
| Into the hand (on foot) | **4** | Backpack (grip behind the head), then grip the drone: the fifth along |
| Throw it up | Left button | Trigger of the hand holding it |
| Fly | W A S D; Space / C up, down; the mouse turns it and tilts the camera | Left stick: up / down, turn. Right stick: ahead / back / sideways |
| Sport (fast) | Shift held | A held |
| Cine (slow, smooth) on / off | Right button | Left trigger |
| Photo | Left button or N | Right trigger |
| Your own eyes / its camera | **4** | X |
| Bring it home | R (0 from your own eyes) | B |

It hovers where you leave it. In its view an **H** marks where you stand, and a strip shows the way home, the distance, its height, speed and battery. It reaches 2 km from you and 150 m above the ground, and its battery lasts 15 minutes; flat, it flies itself home. Photos are in the game only, never saved to your device: they hang on the photo wall in the barn for everyone to see, and one looking down goes onto the plan board. The others in a shared game can see your drone.

## What is out there

Every estate has a farm on the valley road, a hut at the far gate, a bothy on the hill track, a mast on the top and a ruin or two, all on the paper map. Water runs in the burns and goes white where it falls. Deer graze the open hill and run from you; birds circle overhead; gorse grows beside the tracks and reeds by the water. Buildings are solid.

On the first page, **Try the cel-shaded look** draws the game as a cartoon: plain flat colours, light and shade in two steps, and a dark line round the trucks, trees, buildings and everything else solid.

On the first page, **Bendable bodywork** (ticked to start with) makes the trucks' panels bend and crumple in a crash. Untick it to play without, for instance to compare the frame rate. It is the same switch as the menu's Debug page; in a shared game the host's counts.

## The instruments

A rev counter and four dials, each with coloured bands: keep the needles in the green. **WATER** is the one to drive by: if it climbs into the amber, ease off; in the red she is boiling, and a red lamp over the dial comes on before that. A sound truck can be driven flat out up any hill all day; she gets hot from real causes: the radiator low, an old radiator or worn engine, low oil, and labouring (full throttle with the revs low, as with a heavy tow: change down and keep her revs up). The amber lamp is oil pressure, the other red one is the dynamo (lit until she is running).

## Weather

The weather changes as you play: dry spells, showers, steady rain, heavy rain and fog, a few hours of the game's clock each (a game hour is a minute and a quarter). A game opens dry. Choose how wet on the first page: **Weather: Settled (easy), Changeable, or Wet (hard)**.

**Rain wets the whole estate.** The longer it rains, the softer the ground: a stretch she crossed in a dry spell may stop her after heavy rain, and the hill looks darker and muddier. The burns rise and spread, so fords get deeper. After the rain the ground dries again, slowly: the open hill first, the woods much later. A dry spell leaves the ground firmer than usual. In fog you can't see far.

**The forecast:** call the yard (N on desktop, Y in VR) and pick **The forecast…**: what is coming and when, and how wet the ground is now. Go out while it is dry, or take more recovery kit.

In the snow country it snows instead, and the snow gets deeper.

To try it at once: add `&sky=heavy` (or `showers`, `steady`, `fog`, `dry`) to the address; `&wet=1` starts with the ground soaked and the burns in spate.

## Rivers and fords

The river is deep: about a metre of water in its channel, more in spate, and it runs. Where a track crosses a burn it goes down to a **ford**, marked on the map, with a pair of **depth posts** (a black band every 25 cm): read the depth before you go in. As designed a ford has a foot of water over it; after heavy rain much more.

**Deep water** lifts a truck: her wheels carry less of her weight, so she grips less, and a strong current can carry her downstream. **Go through slowly**: she pushes a bow wave, and if the water or the wave reaches her engine's air intake she drinks it and the engine locks solid (the Scout's intake is low). Then: bonnet up (on the Ranger, fold a half of the top up to see in), the spanner in hand: each injector's pipe nut is **ringed** along the top of the engine; hold the spanner on each in turn to crack it (on the Scout, take her plugs out), turn her over on the starter until the water is out, do each one up again the same way, and start her. (While any is cracked she will not fire.) Drown her at speed and a rod bends: she will run weak for good.

**A snorkel** takes her engine's air from high up, so she can wade far deeper. No truck comes with one: the shop's board sells one made for each kind (**Order parts**, **Snorkels**: each line says how high it takes her air in, beside her own intake's height). It arrives in the parts bay; carry it to her (the cars' runs up the right-hand windscreen pillar to her roof with a scoop facing forward; the lorries' is a short pipe beside the bonnet with a mushroom cap; the Ranger's at her left front corner, away from her exhaust; the Drover's out of her air cleaner behind the cab), put it on as any part (VR: hold it to its place; desktop: click), and bolt it with the spanner. With it on, the water has to come up to the top of the snorkel before she drinks. It is black plastic: it never rusts and wants no paint.

## Bridges

Most places where a track crosses the river have a **bridge**, with its **weight limit on a plate at each end** (7.5, 18, 40 or 80 tonnes; on the map too). Nothing stops you: but take a truck over a bridge too light for her and it strains, and well over the limit it gives way and drops her in the river. A Ranger is 7 t, a Surveyor or Carrier about 10, the Drover 17.5, the tank 55. **Beside every bridge is an old ford** ("old ford" on the map): the way across for anything too heavy.

## Places to find

Every estate has places worth going to, on the map: **the old depot** (a concrete yard with its shed and hut, and a truck left there), **two viewpoints** (a cairn on the highest ground by a track or trail), and **an old road** behind a field gate, down to **the old bridge, fallen into the river**, with the truck that went in with it lying on her side below. The estate pays £40 for each place the first time anyone finds it.

**Field gates:** a shut gate stops a truck. Look at it and click (VR: your hand at its free end, and the trigger) to open it, and the same to shut it.

## Checking the frame rate

In VR, the menu's **Settings, Frame rate in view** keeps a small card low in front of your eyes with the frame rate and the game's own time a frame (`js`); the engineer's readout (Debug) is now remembered between visits. To compare picture settings on the Quest add `&scale=0.8` (picture size), `&fov=1` (foveation, 0 to 1), `&patch=off` (no real-shape ruts), `&ground=old` (the ground drawn the older, heavier way) `&ground=close` (the ground's detail pulled in), `&ground=simple` (a plainer ground), `&ground=old` (the ground before the lighter one) or `&water=lit` / `&water=flat` to the address; `&scale=default` goes back.

**A truck nobody is working on is drawn as a few merged pieces** instead of a couple of hundred, so a truck near you costs a third of what it did. Walk up to her (within about 2.5 m) and she is all her separate parts again, so everything on her can be worked and taken off as before; nothing looks different. Sitting in her, her cab's controls stay separate under your hands. `&merge=off` in the address draws every truck in her parts always, to compare.

Call the yard (N; VR: Y) and pick **Check the frame rate here**: you are taken round this estate's busiest places in turn (the yard, the thickest woods, the old depot, the viewpoints, a bridge, the old camp), about ten seconds at each, and what it found (frames a second, the slowest frame, how much was drawn) is written on the engineer's readout (F3; VR: right stick click). On desktop the view turns by itself; in VR, look round slowly. Or add `&bench=1` to the address and it starts by itself. The readout also names the country. In the headset its first line also says the headset's own refresh rate (`fps of 72 Hz`), and how many frames a second came **late** (each one a small judder in the headset), and `&mirror=off` in the address turns the Ranger's working door mirror off, to compare.

## How hard is the job?

Call the yard (N; VR: Y), *Report on a job…*: each truck in trouble says **how hard she is to reach** (easy, fair, hard, very hard, extreme) and why: soft ground, a steep climb, deep water, a bridge too light. Once you have reported what she will take, it says **the easiest way to get her home** and with which truck. The barn's board says the same under *The jobs…*. Rain makes them harder.

## Day and night

Time passes: a whole day and night goes round in half an hour, starting mid-morning, so dusk comes about twelve minutes into a game and the night lasts about as long. The first page's **Time of day** can hold it at day or at night instead.

Clouds drift over on the wind (more and greyer before rain), the hills are shaded smoothly with bare rock in beds on their steepest faces (on a PC, haze lies in the valleys and mist at dawn, the air glows towards the sun and hills rise beyond the estate; the ground near you is finer and cliffs are broken into crags and cracks; real grass grows round you, bending in the wind and lying flat where a truck has driven; the woods are spruce, pine, birch, oak and rowan by the country, swaying in the wind and running on to the haze; the sun casts shadows from trucks, trees and buildings that move with the time of day, colours are richer, and on a flat screen there is soft shading under trucks and in corners and a glow round the sun: the menu's Settings can switch these off), and beyond the estate there are hills on the skyline with mountains behind them, different for every estate.

At night there is a moon and stars, and enough light to make out the ground. Your truck has **headlamps**: the **LAMPS** switch on the dash, beside the engine stop (desktop **L**); they want the master switch on, and light the track some way ahead, dimming with distance. The big trucks (the Surveyor, the Carrier, the Drover and the Colossus) also have **work lights** over their decks: the **WORK** switch right of LAMPS (desktop **P**), with the master switch on; they stay lit while you work round her on foot. On the Quest the game has light for only one lamp at a time, so **with WORK on the headlamps go out** (switch WORK off and they come back); on a PC both shine. On foot you have a head torch that comes on by itself.

## The vehicles

On the first page, **Your truck** chooses what you start with:

- **Tarbert Ranger**: the 4x4. Quicker, handier, an 8 tonne winch.
- **Carrick Surveyor**: a heavy six-wheeled recovery tractor. Nearly ten tonnes, all six wheels driven, slow (about 50 km/h), wants room to turn, and a 15 tonne winch on 60 m of cable. Her cab and controls are the Ranger's; the jib over her tail does not lift yet.
- **Lochaber Scout**: a short-wheelbase utility 4x4 in the style of the early 1960s British ones (flat wings, a flat bonnet, headlamps sunk in the grille panel, a split windscreen, sides that bow out below the windows), 1.6 tonnes and under four metres long, sand-coloured with a white top. Quick, handy, and lighter on soft ground than a truck. Click the bonnet's front edge to lift it; her own small four-cylinder engine is under it. Two seats, a hard-top back, her planks on the roof bars, a small winch. **Her handbrake is a car's**, lying on a console between the seats: pull its grip UP (VR: grip it and lift; desktop: hand on it and move the mouse up, or S) and it clicks up a tooth at a time and stays there; the higher, the harder it holds (a click or two hardly holds her, four or five of the seven hold her on a steep hill). To let it down, press the button in its end: in VR the A (or X) button on the hand holding it, then lower it; on desktop move the mouse down, or W a click at a time. The handbrake key and the controller's button still put it right up or right off. Her **diff lock locks both axles**, front and back (the lever's plate says DIFF F+R): with four-wheel drive in, all four wheels turn as one, so a wheel in the air or on ice no longer takes all the drive; she steers heavily and pushes straight on in a turn while it is in, so take it out once through. For finding the wrecks and getting about; bring a truck for the heavy pulls. **Her body bends**: roll her, drop her off a bank or run her into something and her roof, sides and bonnet crumple where she hit, more the harder; she lies on her bent body on her side or her roof. (Since November 2026 every vehicle's body does, but the tank's armour: a heavy lorry's less for the same fall.) In the barn the **hammer** beats her bends back out where you hold it: a small dint quickly, a crushed roof a bit at a time. Her **tail door** opens (click it; VR: hand on its handle): her kit rides on the floor inside, out of reach with the door and her cab doors shut.
- **Kintail Wayfarer**: a big square four-door wagon with a V8 diesel, two tonnes. The quickest on the road, roomy, with five seats' worth of cab (two of them yours to use), her planks on the roof rack. Click the bonnet's front edge to see the V8.
- **Wetherby Drover**: the wrecker. A 17-tonne six-wheeled recovery lorry with her cab over the engine and a crane over her rear wheels. The jib travels stowed forward along her; to work, start her engine and use the eight buttons in the box on her left side, above her back wheels (hold one): SLEW it round over her tail, raise or lower the JIB, HOIST the hook up or let it down on its cable (all the way to the ground, where you can pick it up), and put her LEGS (just behind her back wheels) out and down (the top button) or up and in (the bottom one). With her legs set she hardly leans when the jib lifts out to the side. Put the hook on a wreck's front tow hook, hoist until her front wheels are clear, let her handbrake off, and tow her home on her back wheels. To get at her engine, the whole cab tips forward: the yellow CAB TILT button on the frame behind the cab, her left side (not with anyone in it). She has no front winch.
- **Lomond Carrier**: a long six-wheeled lorry with a flat deck, folding ramps and a deck winch, for carrying a wreck home. Back her up to the wreck, let the ramps down (a hand on a ramp, or a click), take the hook from her tail to the wreck's front or rear tow hook, and wind in: the wreck is hauled up the ramps on her own wheels (or drive her up yourself, in low range) and comes to rest at the headboard. Take a wheel strap off the deck (there is one for each wheel) and put it over each wheel of the casualty (click a wheel, or let go of the strap over it in VR); a tank wants one over each track. Click a strapped wheel to take its strap off again. With every wheel strapped she is held. **Or simply put her handbrake on** (climb in, or reach the lever): that holds her just as the straps do. Loose and with her handbrake off, she is carried only while the lorry crawls (she slides off if you drive away), and the winch will not pay her out with the straps or her handbrake on. Fold the ramps and drive. To set her down: ramps down, winch out: she is lowered, then rolls down the ramps held back by the cable (take the straps off and release her handbrake first). **Or drive her off yourself:** with her handbrake off, no straps on her, the ramps down and the lorry stopped, back her down the ramps (reverse, if she went up nose first) and she is let go. While she is strapped down her engine still works: the stop knob, the master switch, the starter and the throttle all do what they should. Line her up roughly: the ramps flare wide and have kerbs, but a truck well off the line can still go over the edge. She is rated for 8 tonnes, one at a time, and she turns wide.

On some estates the wreck left longest is a Surveyor.

- **Strathmore Colossus**: a heavy ballast tractor. Twenty tonnes, six wheels, a straight eight, six gears and a low range, about 47 km/h. She is for drawing the low trailer with a tank on it, ninety tonnes in all, up a hill that stops anything lighter. `?place=proving&truck=colossus&fault=sound&with=sixty,thane` tries the whole rig.

- **Cromarty Sixty**: a sixty-ton low trailer, towed by any truck. Reverse up slowly until your tow hook is at the eye of her drawbar and she couples herself, with a clunk (within about a metre is near enough: the eye slides home). The yellow **COUPLING** button on the left of her headboard lets her go; the red one is her parking brake. She follows on her own steering front axle and brakes with the truck. Click her ramps down, take the hook from the head of her deck to a casualty's front, and hold **IN** on her headboard with the towing truck's engine running: she will take a tank. Laden, she wants a firm road. `?place=proving&truck=surveyor&fault=sound&with=sixty,thane` tries it on the test field. Any truck goes up her ramps on her own wheels, six-wheelers and tracked tanks too: the cable hauls her (a tank is 180 kN of pull on the steel), her weight pulls her back, and her tyres or tracks grip the plate. Keep the towing truck's handbrake on while winching (it sets the trailer's spring brakes). Line her up roughly: the ramps flare and have kerbs.

- **Torridon Thane**: a heavy tank. Fifty-five tonnes on tracks, six gears, about 48 km/h on a road. She has no steering wheel but **two steering levers** in front of the driver's knees: pull one back and it slows its own track, so she turns to that side, gently with a little pull and right round on the spot of that track with the lever right back; backing up, she swings her tail the way a car would; pull both back together and she brakes. A / D (or a controller's stick, or the right stick in VR) move the levers for you; in VR take hold of them, on desktop click one and move the mouse down (or hold S). In neutral with some revs a lever turns her on the spot (the more revs, the faster) (which tears up grass). For all her weight her tracks press the ground lightly: she crosses mud that bogs a truck. No winch, no low range, no jack. Her big radiators carry her engine flat out all day if she has her water. Her engine is under the lid of her rear deck (click it from behind her); the driver sits in the bow with his head out. Every estate has one left out on the hill, far from any track, as a fourth job (a ring on the map): she will not start, and something is wrong with a track. Her tracks can let her down: one **thrown** off its sprocket (she will not steer: slacken its tensioner with the spanner at the idler wheel, creep her straight until it seats, do it up again; a track left slack comes off in a turn), one **parted** (join it with the spare links she carries, then walk it on), or a **road wheel seized** (it stands still while the others turn: penetrating oil on its hub). The barn's board sells her; `?place=proving&truck=thane&fault=none` in the address starts in one on the test field.

**Your own truck is a wreck too:** each game she comes out of years of standing her own way: rusted, rusted through, dented, panes broken, doors, wings or bonnet gone, moss on her, perhaps a soft tyre or a dragging brake. (With the "nothing wrong with her" box ticked she still looks it, but starts and drives.)

**Tyre pressure on the big trucks** (Surveyor, Carrier, Drover): the white-knobbed **AIR** lever beside the drive levers (desktop **Y** down, **I** up). Forward lets the tyres down: they spread out and float over mud and sand instead of digging in. Back pumps them up again from the engine's compressor (engine running), for hard tracks, where let-down tyres drag. The TYRES gauge on the dash reads it in bar.

## The barn and its shop

**You start on foot in the barn**, the home base by the road through the yard, with no truck of your own and £6,000 to spend. On its back wall: the **paper map** (where the trucks in trouble are), the **shop's board**, the **shelves** of recovery gear and supplies, the bench, and a marked bay where ordered parts arrive.

**The shop's board.** Desktop: look at a line and click. VR: point either hand's beam at a line and pull the trigger.
- **Buy a truck**: pick her kind, her **colour** (each kind has her own: the Drover in black, camouflage, green or red; the Ranger in army green, yellow, sand, blue or camouflage; and so on), **how she comes** (fully restored, as new; running but rough, her engine sound and her body her age; or a **wreck** that won't start, which you must find the fault in and mend), and **with her kit** or **bare**. She stands in the barn's first free bay, nose out.
- **Order parts**: new, reconditioned (cheaper, and they look their age), or **used from Mr. Hughes**; they arrive in the parts bay by the back wall. **The makers run short**: some days a new part (an engine more often than a filter) is greyed out, "None at the makers today", and can't be had new or reconditioned until a morning brings it back. **Mr. Hughes always has one**, off an old truck, for about a quarter of the new price: worn and grimy, and his note on the board (and on the part when you look at it) says what is wrong with it and which rebuild kit off the shelves puts it right. **Engine and running gear** are by size and fit every truck of that size (a heavy starter motor, a light radiator...); **Body** parts are for one kind; so is a **snorkel** (its own page).
- **Your trucks**: each of your trucks, with a picture. One standing in the barn (or the yard's row), stopped, with nobody in her and nothing hooked to her, can be **sent away**: she is sold back for half her price (in the condition she was bought), and the kit and supplies still on her are paid back in full. A truck out on the estate has to be brought back first (the yard's radio can do that).
- Every truck on the board has a **picture** of her beside her name; each colour shows as a patch of it.

**The shelves** never run out. Each thing has a **tag** on the shelf's edge under it, with its name and price, and the shelves are laid out in sections, each with a sign over it, by what things are for. The colours are the same in the Tab panel's headings: **yellow** the **recovery kit** (planks, shovels, strap and block, kinetic rope, hand winches, lifting bags), **orange** **equipment** (booster packs, the jack, drain pans), **white** **supplies**, used up (fuel, water, oil, starting spray, filler, track links, rebuild kits), **blue** **parts** (batteries, the engine kit). (The hand tools, wire brush, hammer, primer and paint, are in everyone's backpack.) A truck bought bare has **no jack**: take one off the shelves (£40). Take a thing off them (VR: grip it; desktop: look at it and click) and it is paid for; put it back (let go of it at the shelves; desktop: look at them and click) and you are paid back. **Load a bare truck by hand**: planks, shovel, strap and rope go on her at her kit's places, as ever; a can, the booster pack or batteries go on **her load floor** (VR: let go of it over her bed or deck; desktop: look at her bed and click). From then on she carries it. **The repair gear goes in her lockers** (the booster pack, the batteries, diesel, water and oil, more than one of each if you like): open a locker's door (a click on it; VR: hand on its handle and the grip or trigger), then put the thing in (desktop: look into the open locker and click; VR: let go of it inside). Shut, its gear is out of sight and out of reach. The **Tarbert Ranger** carries a real **spare wheel** in her bed (it fits her wheels) and has a tool chest across the front of her bed, against the cab (its lid lifts): let her **tailgate** down (a click on it; VR: hand on it, grip or trigger) and get up into the bed (desktop: **Space** or the controller's X beside her bed or at her tail, the same again or walk off its edge to get down; VR: pull yourself up by grabbing the world); the **Wetherby Drover** her locker bodies, three doors a side; the **Carrick Surveyor** a locker each side behind the cab; the **Lomond Carrier** a long locker under her deck each side. What doesn't fit goes on her floor. The **Lochaber Scout** and the **Kintail Wayfarer** carry theirs inside, on the floor behind the seats. Anything goes on a truck, the bench's things too (Q beside her, or put it in a locker or on her bed): each takes the room its shape takes and goes near where you put it; when there is no room for it, it doesn't go. **Her recovery kit rides on her outside**, each piece in its own holder (brackets for the planks, clips for the shovel, brackets for the rope, strap and hand winch, a cradle for the lifting bag), so you can see where each goes; the Scout and Wayfarer carry their lifting bag on the left side and ramps on the roof rack.

For testing: the first page's **plenty of money** box (or `?money=rich` in the address); **Start with a truck** on the first page still gives you one in the first bay, as before.

## What each truck carries

Each kind of truck goes out with her own kit, so it matters which trucks go out together. The **Tarbert Ranger** carries everything the shed has (booster pack, charged batteries, cans of diesel, water and engine oil, in a row at the front of her bed) and the whole recovery kit. The **Wetherby Drover** has her crane and a strap, little else. The others something between: the Lomond Carrier diesel, planks, a strap and a rope; the Lochaber Scout diesel and water inside, planks on her roof, a shovel and a rope; the Kintail Wayfarer diesel, water and oil, a shovel, a strap and a rope; the Carrick Surveyor planks, a shovel and a strap. Take a thing off her by hand (desktop: look at it and click) and use it; let go of it and it goes back on her. The barn's bench still has its own. A truck bought with her kit carries it; one bought bare carries nothing until you load her.

## Calling the yard

Stuck, and nobody to pull you out? **Call the yard** (on the menu: VR **Y**, desktop **N**, then Call the yard). VR: press **Y** and a card stands in the air in front of you; **push a line with your right hand**, or point at it and pull the trigger; **Y** again shuts it. Desktop: **N**, then **move the mouse to a line and click** (while the card is open the mouse moves down its lines, not your view; the number keys and the wheel still work); a controller's Menu on foot; on a touchscreen, the Menu button.

- **Back to the yard**: in the driving seat, your truck with you in her; on foot, just you, back in the barn (the same as holding Backspace).
- **Report on a job**: what one of the trucks in trouble will take to get home (see the recovery jobs below).
- **Send a truck out to me**: pick any kind (each has her picture) and the yard sends one, new and with her own recovery kit, to stand on firm, clear ground near you, facing the truck you are with, so her winch is toward her. Climb in, start her, and pull yours out. Calling a kind that is already out brings that same truck to you again. Each call costs £25.
- **Send a truck back**: called the wrong one, or done with her? Pick her here and she goes back to the yard (not with anyone in her or anything made fast to her). Within two minutes of the call you get the £25 back.

## Pay

The estate pays for the work, once a game each: getting a dead truck running (£50; one of the trucks in trouble, £75), every **numbered marker post** on the road up from the yard (£20; a truck must be driven past it), the **far gate** (£100), each truck in trouble **brought home** (£200 to £300), all of them home (£250 more), and every **squeaky hinge** you oil (£5). When a dead truck first runs, the board says how long it took from when you first came up to her ("She runs (after 12 min 40 s)"): time yourself finding the fault. A board pops up in front of you with a chime when you earn (or spend); the money you have is on the top line (desktop) and at the end of the game. A truck bought restored or rough already runs, so starting her earns nothing; a wreck bought and got going does. The track starts under the **yard's arch** (red and white) and ends under the **far gate's** (chequered).

## The recovery jobs

Three more trucks are out on the estate in trouble, each ringed in pencil on the paper map. Get all three home to the yard: that is the end of the game.

- **One bogged to the axles**, just off a valley road. She will not drive out, and she has something wrong with her besides (see below). Stop on the road behind her, take your winch hook to the tow hook at her tail, and wind in **with your foot on the brake** (or it is your truck that moves).
- **One went over the edge**, on her side below the hill track, beyond the far gate. Stop on the track above her with your nose toward her, put the hook on her high side (the chassis rail, or the edge of the cab roof) and wind in until she drops onto her wheels. Lying over has let air into her fuel line: bleed it before she will start (and she may have worse wrong with her).
- **One dead on the hill**, near the top of the hill track. She won't start: her stop lever has seized and there is air in her fuel, and on some estates she has worse wrong with her.

**How bad is each one?** Every truck in trouble is one of four kinds of job, and no two on an estate are the same kind:
1. **Quick fixes**: mended with what a truck carries (the backpack's tools, her kit, fuel, water, oil, starting spray, the pump).
2. **Carried parts**: she wants a part carried out to her (a starter, a radiator, a wheel, plugs, a coil...).
3. **A crane job**: a major part lifted in (her engine), with the Drover's crane.
4. **Low loader or tow**: not mended out there (her gearbox is stripped: she revs in gear and goes nowhere). Carry her home on the Carrier's deck, or tow her.

Nothing tells you which: **go out and look**, with the same checks as for any fault (the Scout is quick for it). Then **report it**: on the yard radio (N; VR: Y), *Report on a job…*, pick her and what she will take; or on the barn's board, *The jobs…*. The board then shows each job's report and **what to bring**, so the others can load up. A report can be changed while she still lies where she was found; once she has been moved it stands, and if it was right the estate pays a **scouting fee** when she is home.

No two wrecks are alike: each has her own age, rust and paint. Rust starts where it does on a real one, along panel edges and seams, door and wing bottoms and the sills, and spreads in from there; the holes are where it started. An old one may have lost doors, bonnet panels, a wing, her bed sides, tailgate, lamps, mirrors, bumper or windscreen, and be rusted through in places (any kind of vehicle, not only the Ranger). She always has her wheels, though a tyre may be soft or flat: the **foot pump** in your backpack (desktop **5**; VR, fourth in the ring) puts it right, held at the wheel. A rear brake may have rusted on: drive her a few lengths in low range and it frees. The one left longest may be standing on the hill track, in an old byre beside it, or grown over in the bushes. The drone is the quick way to find them. With friends, take a job each or work one together.

## The field generator

A diesel welder-set on a wheeled frame, bought from the barn's board (**Order parts → Field generator**). It brings the workshop's power out to a wreck. **The welder, the battery charger and the work lamp work from it.**

- **Moving it:** grip its handles (desktop: click its frame) and wheel it like a barrow. Firm ground is easy; in soft ground you slow and in a bog you stop. Put it in a truck's bed to take it further, or hang it on a crane's hook by the eye on top.
- **Fuel and oil:** it comes dry. Look at the filler on top to see what's in the tank, and tip a jerry can over it (desktop: look at it and hold the click). The oil filler on the engine's side shows the dipstick; engine oil goes in there.
- **Starting it:** set the **decompression lever**, the red knob on the cylinder head (VR: trigger at it; desktop: click). Then pull the starting cord hard: grip the black handle over its wheels and pull your arm back fast (desktop: hold the left button on it and pull the mouse back toward you, briskly; a controller's A just holds and pulls). The lever drops partway through the pull. If the flywheel is spinning fast enough, it fires and runs up to speed. A slow pull, or one without the lever, won't do it.
- **Stopping it:** the red knob by the injection pump. It also stops when it runs out of diesel, and its low-oil switch stops it after a few seconds if the oil is low.
- **Its panel:** a voltmeter, an hour meter, a breaker and two sockets.
- **Welding in the field:** take the welder from the bench and carry it to the generator. Look at a socket on its panel and click (VR: hold the welder and pull the trigger at the socket) to plug its lead in. Then weld anywhere within the lead's **15 m** while the generator runs: holes are welded as in the barn. Welding makes the engine work: you hear it labour and see darker smoke. Weld on and on and the **breaker** pops out (the welder stops): let it cool, then click its red button to push it back in. Walk off with the welder beyond its lead and it pulls out. Click the socket again to unplug.
- **The battery charger** (under the bench): plug its lead into the generator, carry it to a truck within the lead's reach, open her battery locker and click at her batteries (VR: let go of it there) to clamp it on. While the generator runs it charges her batteries back up (flat to full in about three minutes on good volts; slower on weak ones). A click on it takes it off.
- **The work lamp** (standing at the bench's end): plug it in and put it down where you look (a click at the ground; it faces the way you look). With the generator running its glass lights; after dark it lights the ground in front of it, in place of your head torch while you are within 25 m of it.

## The small generator

A compact diesel set in a tube cage, small enough to carry and to ride in a **Scout** (every Scout goes out with one on her load floor, about 3 litres in its tank). Also on the board (**Order parts → Small generator**, comes dry). It powers the **welder**, the **battery charger** and the **work lamp** exactly as the big one does: the same sockets, leads and breaker.

- **Starting it:** one big **green button** on its panel. VR: put your hand on it and pull the trigger (or squeeze the grip). Desktop: look at it and click. Its starter turns it for up to three seconds and lets go once it has caught. **Press the same button again to stop it.** It can run where it rides in the Scout: plug the welder's lead in there and weld within 15 m.
- **Fuel is its only upkeep:** a jerry can tipped over the filler cap on top (desktop: look at the cap and hold the click). 5 litres runs the welder about three and a half hours. Dry, the button only turns it over. No oil to keep: its sump is sealed.
- **Its breaker** carries the welder alone all day; the welder and the lamp together trip it in about a minute.
- **Carrying it:** like a part, by the top rails of its cage (28 kg: two hands lift it in VR, as other heavy parts).

**The grinder is cordless:** it works anywhere, out of the barn on its battery (about five minutes of grinding on a full one; the aim line shows what is left). Flat, put it back on the bench to charge (a minute and a half), or plug its charger into a running generator's socket like the welder's lead and put it down beside it (two and a half minutes). It doesn't grind while it is on the generator's charger. In the barn it never runs down.

**Taking the welder and grinder with you:** get into a truck with them in your hands and they are stowed on her (where there is room); or stand beside her and press **Q**. Beside her, **Tab** (VR: the row under the backpack's ring) takes them out again.

## The jet suit

**Buy one in the barn:** it stands on the top shelf under the EQUIPMENT sign (£600, its tank full). Any truck carries it: with it in your hands click her load floor or an open locker, or press **Q** beside her. Small turbines on your back and on each forearm: the triggers are the throttles, and you steer with your arms, the thrust going the opposite way to where your hands point. About eight minutes of hovering on a full tank.

- **Putting it on:** set it down on the ground (left click at the ground with it in your hands), then look at it and **left click**: it is on (**X** picks it up instead). **VR:** crouch, put a hand on it lying on the ground and pull the trigger.
- **Taking it off:** shut down, on the ground, **Q** (VR: once the turbines have stopped, hold the red start switch with your right trigger for a second; the card over your left fist says when): it is set down in front of you. Pick it up and stow it on a truck as anything else.
- **Desktop flying:** **X** lights it up (three seconds) or shuts it down. Lit: hold **Space** / **C** to open or close the throttle (it stays where you leave it), **W A S D** swing your arms (back to fly forward), the mouse turns you.
- **Controller flying:** **LB + X** lights it up or shuts it down. Either **trigger** is the throttle (both arms together; let go and it idles), the **left stick** swings your arms (forward to fly forward), the **right stick** looks round. On the ground shut down, **B** takes it off.
- **VR flying:** touch the red button on top of the left forearm pod with your right hand and pull the trigger to light it. The jets blow out of the front of your fists, so arms down and both triggers squeezed: up. Hands swung back: forward. **Point one fist forward and one back and you twist round** (left fist forward, its jet blowing ahead: you turn left); fists back down and the turn stops. In the air the right stick snap-turns too. A card over your left fist shows the fuel and what the hands do.
- **Fuel:** lay it down (or hold it in your other hand), take a jerry can and pour at the cap on its orange tank (desktop: look at the cap and hold the click).
- The turbines take a couple of seconds to spool up, so open the throttle early and close it early. Let go and you fall. You hear them whine up as they light, and roar flat out.

## The recovery kit

Your truck carries gear for getting unstuck, hers or a friend's.

**Getting it off her:** stand by a truck (within about 7 m) and press **Tab** (desktop): under "In your hands" the panel shows **everything she carries**: her recovery kit (a picture of each kind with how many she has), her supplies, her equipment and the parts she carries. Click one (or choose it with W / S and press Enter) and it is in your hands. **Q** with a piece in your hands puts it back on her from anywhere near her. In **VR**, reach behind your head as for your tools: with a truck beside you, her kit hangs in a row under the backpack's ring, small; grip one and it is in your hand, full size. Each piece also still hangs at its own place on her, and can be taken there as before.

**Packing up:** beside her, open the menu (desktop **N**; VR **Y**) and pick **Pack up her kit**: every piece of hers lying about or rigged within 30 m goes back on her in one go. What is still working stays where it is (a strap with a cable through its block, a rope between two trucks, a hand winch pulling, a lifting bag with air in it, a plank with a wheel on it, a wheel strap holding a truck down); the line says how many.

- **A pair of drive-up ramps** (the **Tarbert Ranger** carries two, lying on her bed floor on the right; £45 each on the barn's floor in front of the planks' rack). Steel, each rising over 70 cm to a flat top 28 cm up with a stop at its end. Take one (desktop: click it; VR: grip it): it rises the way you look (VR: the way your hand points), and **R** turns it end for end. Near a wheel the pale ramp shows how it will lie, and the bottom line says which: **to drive up** (its low end at the tyre) or **a chock** (its tall end against the tyre). One ahead of each front (or rear) wheel, drive on gently in low first, lift off when her nose has risen and brake: she stands on the flat tops, the stops in front, with room to crouch under her. Too much throttle climbs the stops and drops her off the far end. **On a hill**, a ramp's tall end against the downhill side of a tyre holds her as a chock, if her handbrake does not.
- **Four planks**, in a rack along the left side of the bed. Click one (VR: grip it) and carry it to a wheel: a pale plank shows where it will lie, and near a wheel it is wedged against the tyre. A wheel on a plank stands on firm wood instead of digging. Two planks across a ditch make a bridge, if you cross gently: they tire, crack and break under too much. In a bog they sink in time. Pick them up again afterwards.
- **A shovel**, along the right side. Click the ground near you to take a spadeful out (VR: blade to the ground, trigger), and again to throw it where you look (VR: the way the shovel points). Dig the ridge out from under a grounded axle, fill a rut, or build a ramp. The ground keeps what you do.
- **A strap and snatch block**, on the right side. Put the strap round a tree (any grown one) or a post (look at it and click; VR: the trigger with it at the trunk: letting go only puts it down). While you rig it, the next step is ringed in yellow, with dots running to it from where you are (the nearest tree for the strap, then the hook, then the block, then her own tow hook), and spelt out on the bottom line (desktop). Take the winch hook to the block and click (VR: trigger) to pass the cable through it. Then hook back onto your own front tow hook for a **double line** (twice the pull, half the speed), or onto something else to pull round a corner. The strap takes less the narrower the angle between the two lines, wears if you work it near its limit, and parts if you go over. The place you look at is the one it goes on: the bottom line names it ("put the strap round the tree, 13 m"), and every tree or post it could go on within 14 m has a faint ring. With a tree aimed at, a line of dots runs from your truck's winch to it: where her cable will go, so you can see it clears a bank. (A rope with one end on: the dots from that hook; a hand winch round its tree: from the tree.) Before you aim at one, the ringed tree is the one most in line with the way she has to come out: ahead of her nose, or, if she is on her side, on her underside's side (the way to pull her back over).
- **A kinetic rope**, beside it: nine stretchy metres between two trucks' front or rear tow hooks (look at a hook and click; VR: trigger). Leave some slack and drive off: the run-up goes into the rope and pulls the stuck truck far harder than a steady tow. Too fast and it snaps, and every hard snatch frays it.
- **A hand winch** (the **Lochaber Scout** carries one; £150 from the barn, hung on the wall over the planks): a lever-worked puller with 20 m of wire, for getting yourself out with nobody else there. **Sling it round a tree or a post** (desktop: carry it, look at the tree and click; VR: trigger at the tree), then take its hook to **any of a truck's tow points**, her roof rails too, and click (VR: trigger). Then **work the lever**: desktop, look at the long lever's end and hold the left button; VR, grip the lever's end and swing it to and fro. Each swing draws in 5 cm. It hooks onto any truck, big or small, and a light pull on a big truck (a nudge, a small tip) works; but its lever has a **shear pin**, and a swing that would pull harder than about 2 tonnes **breaks it**: the winch drops off, out of action (another is £150 at the barn). The short lever lets the wire out. To **right a truck on her side**, hook her uppermost rail and pull toward her underside: a Scout comes back onto her wheels; a big truck breaks the pin (bring another truck). An **amber ring** shows where it goes next: the nearest tree to sling it round, then the nearest tow point its 20 m of wire reaches (a truck beyond that says so). Take the hook off again by clicking its hook (right click while carrying it takes it off the tree).
- **A lifting bag** (the **Lochaber Scout** carries one; £190 from the barn, beside the hand winches; every truck has a place to carry one, rolled up: put it away on her with Q or let go of it at her): an exhaust jack. Lay it flat on the ground under a truck where she is off the ground (desktop: look at the ground there and click; VR: let go of it there), then take its hose to a **running engine's exhaust**, hers or a friend's truck's, and click (VR: trigger). The exhaust blows it up and it lifts her: hard while it is flat, less as it rounds. A **Scout on her side** goes back onto her wheels with the bag under her side, **even alone on her own exhaust**: hose on her own tailpipe, climb in (her door is on top), start her, set the hand throttle up a little and get out. A big truck only lifts a little. Take the hose off (click its end) and it lets her down. An **amber ring** marks the hose's end when the bag is lying with its hose free (often under the truck, seen through her), and, with the hose in hand, the exhaust it reaches; a tailpipe tucked under her bumper is taken by looking at her there.
- **Putting a piece back:** while you carry one, its place on your truck is ringed (a plank's place also shows as a pale plank), seen through the truck from anywhere near. Walk up to the ring and look at it: when it turns **green**, click (VR: let go with your hand at the ring) and it goes back on. The bottom line says when you are too far off. A rope with an end still on a truck comes off the hook first. **Q** puts a piece down where you stand.

## Parts that come off

Putting old trucks back together. Everything else is bolted or screwed on: the doors, the bonnet (or its side panels), the wings, the bumper, the tailgate and bed sides with **bolts** (the **spanner**, 3 on the hot bar), the headlamps, mirrors and windscreen with **screws** (the **screwdriver**, 7: VR, fifth in the backpack's ring). When something is in the way, the prompt names each part and, where its fixings want the other tool, which one; holding the wrong tool at a part says which it wants.

- **Finding them:** with a tool in hand, point it at a part (desktop: look at it; VR: bring the tool to it): the part **glows**, and each of its bolts or screws has a **ring** round it that you can see through whatever is in front, bright where one is still in, pale where it is out. The prompt counts what is left. If another part is in its way, **that part glows blue** instead and the prompt says to take it off first (the radiator is behind the bonnet's top on the Ranger and under the bonnet on the cars; the Drover's wants her cab tipped). With empty hands, looking at a part says what holds it on and which tool to take.
- **Undoing them:** with the right tool in hand the bolt or screw heads show on the trucks near you. Hold the tool to one (desktop: look at it and hold the click; a controller: hold A; a touchscreen: press and hold; VR: the tool's tip on it and hold the trigger): a ring fills over a second and a half (up to two on a rusty old wreck), the tool turns with a ratchet's clicks, and it is out. When the last one is out the part is loose: put the tool away and lift it off. Pale heads are ones that are out of a part still on her; hold the tool to one to put it back in.
- **Desktop / controller / touch:** look at a loose part and click (A, a tap): it comes off and you carry it. Look at the ground and click (or **Q** / **B**) to put it down; look at a part on the ground and click to pick it up. Look at an empty place on any truck of the same make and a pale copy shows it there: click and it goes on, loose: then its bolts or screws go back in.
- **VR:** a grip on a loose part takes it (the other hand can, while one holds the tool). A heavy one (the load, a bed side) drags along the ground in one hand; put your other hand's grip on it too and you lift it between them. Bring it to its place (the pale copy shows) and let go: it goes on. Let go anywhere else and it lies on the ground.

**Down to her frame:** every truck strips right down to her frame, axles, wheels, engine, seat and steering wheel. After the doors, wings, lamps and bonnet come the grille, the panel in front of the screen, the screen's frame, the cab's sides and back, the roof and the engine bay's side walls (the Scout and the Wayfarer: their whole body sides). Work from the outside in: a part that something hangs on (a cab side with its door, a grille with its lamps) won't come off until that is off, and won't let it go back on until it is back itself. The Drover's cab parts come off with her cab down. Take kit off a roof before the roof, and the winch hook off its rail: with the roof off there is no roof rail to hook. Every panel restores as any other. The rear bodies come off too: the Surveyor's locker body and wheel guards, the Carrier's headboard, kerb rails and mud flaps, the Drover's locker bodies and mud flaps. A locker body takes its lockers (and any work lamp on it) with it, so empty them and take her kit off its sides first. Holding a part that won't go back on, look at its place: the prompt says what it hangs on. With her cab stripped you can walk in where it was.

**The parts yard** beside the shed has one of every part of each make of vehicle in the game, new, on pallets under a board with her name. Take one (a click, a grip) and another is still there: it never runs out. Not wanted after all? Put it back down in the yard and it goes back on the stock.

**The gearbox** comes out too, behind the engine: take the engine out first, then the four bolts on the sides of the gearbox's case, and lift it out by the lifting eye on top of it (the Drover's crane for a heavy truck's; both hands for the Scout's or the Wayfarer's, 45 kg). A new one goes in the same way, before the engine goes back. That is the cure for a stripped gearbox (she revs in gear and goes nowhere): get her home, then swap it in the barn. The board sells gearboxes (a heavy one is left outside the barn for the crane).

**Carrying parts:** put a part down in a truck's bed or on her deck (desktop: look into the back and click; VR: let go over it) and it rides with her, her load heavier by its weight. Take it out the same way. The Ranger's bed, the Carrier's deck, the Drover's deck between her lockers, and the floors behind the Scout's and the Wayfarer's seats take them; the Surveyor's shut box body does not. **A part takes the room it takes**, lying flat: it goes in where it fits, slid forward against what is there, and when there is no room the line says so and it goes on the ground instead. A long one may stick out over her tail. **When the floor is full, parts stack**: a wheel goes on a wheel, a wing on a wheel, and wings nest one inside another, up to about a bed side and a half high; take one from under a pile and what was on it comes down. A Ranger's bed (behind her tool chest) takes three wheels, both front wings, a radiator and a starter. She no longer comes with the old crate, spare and canopy hoops in her bed: her bed is for what you carry. A whole engine fills a small truck; the Carrier's deck takes many wheels. Its weight rides where it lies: loaded at the back, she sits down at the back.

On desktop you can walk in past a front wheel and stand at the engine: only her cab, her bed and the engine itself are solid.

**The radiator** comes out too (four bolts). Her water goes with it: a radiator put back in is empty until you fill it from the can.

**Turning a part you carry:** in VR it turns with your wrist, any way up. On desktop **R** turns it a quarter turn and **Shift+R** tips it over.

A part keeps its own look: a new door stays new on a rusty truck, and an old one stays old, dented and rusted through as it was, on a smart one.

A part fits any truck drawn the same there: a Ranger's mirror goes on a Surveyor or a Carrier (they share her cab), not on a Scout. A truck is lighter by what has come off her. A Ranger's bed side won't come off while her planks or tools hang on it.

## The doors

The cab doors open: click a door (desktop), or take its handle (VR), from the seat or from outside. Handy for seeing the ground beside her.

**Squeaks.** On an old truck the hinges are dry: her doors and bonnet squeal as they swing, and her steering's kingpins as you turn the wheel standing still. A squirt of **penetrating oil** (key 3) on the hinge quiets it (two for a bad one): look at a door's or the bonnet's hinge, or the top of a front wheel's hub for the kingpin, and click (VR: the nozzle to it and the trigger).

## The map

There is a paper map of the hill on the shed's back wall and another tucked into the dash on the passenger's side: tracks in black, old ways dashed, roads in red, plantation green, wet ground blue, squares of one kilometre. A small red arrow marks where you are and which way you face. **You carry a copy:** on desktop **M** takes it in hand to read (M again or Q puts it away; it is in the Tab list and can go on any hot bar key); in VR it hangs in the backpack's ring after the drone (reach behind your head with the grip): grip it and raise your hand to read it.

## Just want to drive?

Tick **For testing: a truck with nothing wrong with her** on the first page. Master switch on, hold the starter, and go.

### Two in one truck

There is a passenger's seat. Go to the door on her right-hand side and climb in as you would the driver's (the prompt says which seat). A passenger rides and looks about, and works nothing. Get out the same way you would as driver. The passenger can work every control the hands reach: the wheel, levers, switches, starter, and the same keys; only the pedals are the driver's.

### Talking, towing

- **Voice:** tick *Voice chat when playing together* on the first page (each of you). Near each other you just talk. Further off, use the handheld radio: on desktop hold **B**; in VR take it from your left shoulder with the grip and hold the trigger.
- **Towing and righting:** another truck's winch hook goes on your tow hooks, your sides or your roof's edges. Out of gear, handbrake off, and you can be wound in. On your side, a pull on your uppermost rail from the side your wheels face sets you back on them.

## Finding the fault and fixing it

**Reaching the engine on desktop:** stand by a front wheel, face it and **jump** (Space) onto the wing; press **C** to crouch over the engine (again to stand); walk off to get down. In VR, grip and pull yourself anywhere: nothing stops a pull.

You start in a forest yard, facing a tin shed with a workbench in it, the truck beside you.

**Stuck? Ask the old mechanic.** He will tell you what is most in the way and what to do: **H** on desktop, **View** on a controller (on foot), in VR **B or Y** (on foot or in the seat; a click of the right stick in the seat as well). It is a cheat, and only if you ask.

**The end** is the far gate, a kilometre up the track: stop there and pull the engine stop. **A or X** (VR), **Enter** or the controller's **Menu** starts again with something else wrong.

Each game she has one thing wrong. Nothing tells you which: you have the starter, the gauges, the smoke, the sound, and what you find when you look.

**In the cab** the master switch and the starter are left of the wheel (in the two cars the master alone; their starter is right of it); the engine stop, the lamps and the dials are right of it, all within reach of the driver's seat. Nothing is hidden behind the wheel's rim.

**Her engine's sound** is worked out from her cylinders and her exhaust pipe as she runs, over recordings of real diesels: she barks when she works hard. Each kind's own exhaust gives her own note: the Ranger's tall stack, the Drover's short fat one, the Scout's thin pipe under the floor, the Wayfarer's twin pipes and their V8 burble.

**Each vehicle has her own engine.** The old trucks (the Ranger, the Surveyor, the Scout) breathe without help. The later ones (the Carrier, the Drover, the Wayfarer) have a turbocharger: floor it from low revs and she clears her throat in a cloud of black smoke and pulls harder a second or two later, once the turbo has spun up (you hear it whistle). F3's readout shows the boost. (To compare: add `&sound=loops` to the address for the recordings alone, `&sound=pipes` for the computed pipes alone.)

**Your tools** (in your backpack): an old needle multimeter, a spanner, a can of penetrating oil, a foot pump, a screwdriver. You see each at work: the meter's probes go on the terminals and its needle swings to the reading; the spanner pulls round a bolt in strokes and the bolt backs out and drops free (an old truck's bolts squeal); the oil can squirts and the oiled part drips; the foot pump is trodden by the wheel, wheezing, its gauge climbing. On desktop your gloved hand holds the tool you carry, and the mouse wheel takes each tool in turn (in the view from behind it zooms). **On the workbench** beside her: a booster pack, a charged pair of batteries, a jerry can of diesel, a can of water, a can of engine oil. Whatever you let go of goes back where it lives.

**On the truck:** the battery locker (her right side, under the back of the cab: its flap drops open); the fuel filler (on the tank, her left); under her left bonnet panel, the fuel filter with its bleed screw on top, the lift pump's priming lever low on the block, the injection pump's stop lever (red knob), the dipstick; the oil filler on top of the engine; the radiator cap.

**An oil change.** A truck's oil wears as she runs, and so does her oil filter: old oil is black on the dipstick (fresh is amber), and old oil and a clogged filter bring her OIL dial down. The wrecks out on the hill have had none for years. To change it: drive her up on the **drive-up ramps** if you like (room to crouch under her), and set a **drain pan** down under her sump (it stands on the floor by the bench, and the barn's shelves sell them; desktop: crouch, look under her at the ring and click; VR: hold it there and pull the trigger). Then the **spanner** on the **sump plug**, low on the back of the sump: it comes out and her old oil runs into the pan (with no pan, onto the ground; with her engine running she pumps it out four times as fast, so don't). Hold a new **oil filter** (by the bench, or the shelves) at the old one, the blue can on the left side of her engine: a click unscrews the old one, another screws the new one on. When the oil has stopped running, the plug back in, the oil filler cap off and fresh oil poured in until the dipstick reads full. Oil left in her mixes with the new, so drain her right down. Take the pan back to the bench to empty it. Under her, the places are found by feel: on desktop, look straight at the ring and click, even with a wing or a wheel in the way.

**What you hear working on her fuel.** Each stroke of the priming lever thunks as the pump's diaphragm draws in, and with the bleed screw open you hear what comes out of it: a dry puff of air while nothing reaches it, a sputter of small wet pops while it is froth (fewer gaps as the air goes), then a steady wet squirt once it is solid fuel. That is the sound to pump to. The open drain tap under the glass bowl trickles as long as anything runs out of it. A seized stop lever squeals as you work it, less as it frees, and gives with a clunk. Starting spray hisses steadily while you hold it. Cracked injector nuts spit in time with the cylinders as she turns over.

**Where the tools go.** Hold a tool or a can by a truck and every place on her it is used at is **ringed**, seen through her, and named on a small tag with what to do there: the spanner's bleed screw and injector nuts, the oil can's stop lever, each can's filler, the starting spray's air intake, the multimeter's batteries. A pale ring says something is shut over it, and its tag what to open first (her bonnet, her battery locker). With her bleed screw open, the priming lever is ringed too, whatever is in your hand: pump it. On desktop the line at the bottom names the ringed place nearest your look. The rings show every place a tool goes, on a sound truck as on a broken one: they never say what is wrong. Turn them off in the menu (N; VR: Y): Settings, Where tools go.

| | VR | Desktop |
|---|---|---|
| Get a tool out | Squeeze a grip with that hand behind your head; take a tool from the ones that appear in front of you | 1, 2, 3, 5, 6 |
| Take a thing from the bench | Grip it | Look at it and click |
| Put it away | Let go of the grip | Q (or the tool's key again) |
| Open the locker, take a cap off | Trigger or grip with your hand on it (or point and trigger) | Click it |
| Read the batteries | Hold the multimeter by them, locker open | Look at them with the multimeter out |
| Bleed screw | Spanner's jaws on it, turn your wrist | Click it with the spanner out |
| Primer, stop lever | Grip it and work it | Click to put a hand on (it works itself); click again to stop |
| Dipstick | Grip its ring and draw it out | Click it; click again to put it back |
| Penetrating oil | Nozzle at the part, trigger | Click the part with the can out |
| Pour | Tip the can over its open filler | Look at the open filler and hold the click |
| Booster pack, charged batteries | Let go of them at the open locker | Click the open locker while carrying them |

**The starter motor can be the trouble too.** A truck may be found with a starter that has **seized** (press the button: one heavy clunk, the voltmeter sags and stays down, nothing turns) or one **worn out** (she groans over slowly, never fast enough to fire, though the voltmeter hardly dips). Either way her batteries are good, which is the clue: flat batteries click and click and the volts collapse. She can still be bump-started (towed, or rolled downhill in gear). To mend her: the starter is low on the engine on her right (the Ranger and her kind: under the right bonnet panel; the Scout and the Wayfarer: bonnet up; the Drover: cab tipped). Two bolts with the spanner, lift it out, and fit a sound one **of her size**: off another truck that takes it, or new from the board in the barn. Put its two bolts back in: until then it only whirs.

**Water in the fuel:** she cranks well and puffs **white** smoke but never fires (or catches and dies when you ask her to work). Look at the little **glass bowl** under her fuel filter: water lies at its bottom as a clear layer under the amber diesel. Open the **drain tap** under the bowl by hand (VR: press it; desktop: click it) until amber runs, shut it, then bleed the air out at the filter's screw and prime, as for an empty tank.

**Starting spray** (a red can: in every truck's kit and on the barn's shelves): a second or two squirted into her **air intake** (the round air cleaner: under the Ranger's right panel, under the cars' bonnets, behind the Drover's cab) while she is cranked, and she fires on it even turning slowly or worn. It is a test too: if she barks on it and then dies, she turns and has compression but the **fuel is not reaching her**; if she will not fire even on it, it is her turning or her compression. Don't overdo it: too much and she **knocks** hard, which wears her engine.

**A worn engine** spins over quickly and easily, smokes white, and won't catch cold: the spray gets her going, and warm she runs, weak, smoking grey and using oil. **A seized engine** won't turn at all: the starter clunks in and strains (a seized starter just clunks). Neither is mended out on the hill: she wants a new engine.

**The compression gauge** (the backpack's sixth tool; desktop **7**): with her bonnet up, screw it in at one of her injectors along the top of the engine (a click; VR: its end to the injector and the trigger). Crank her (with the stop pulled, so she doesn't start), and its needle holds the highest the cylinder squeezed to: about 30 bar is sound. Look at it to read it; click (grip) to take it out, and try another cylinder.

**The Lochaber Scout is a diesel** (since 22 Nov 2026; she was petrol before): a 3.4 litre four, as the 80s utility 4x4s had, about 98 hp, revving to 3600, with five gears. She starts and stops like the trucks: master on, the **stop** knob in, the starter; pull the knob to stop her. Her injectors, bleed screw and stop lever are under her bonnet lid. (The old petrol engine, with its choke, carburettor, plugs, distributor, coil and the **spark tester**, is kept in the game for engine swaps later; no truck has it for now, so the spark tester has nothing to test.)

**Changing a wheel.** A tyre with no rubber on it, a broken wheel or one perished past pumping wants the spare. **Undo the wheel's nuts first** with the spanner (2), while she stands on it (in the air, the wheel just turns). Then the **jack** (in every truck's kit): look at the wheel's tyre with it in hand (VR: bring it near the tyre): a pale jack shows where it will stand, at her jacking point on the frame beside the wheel, its handle straight out to her side; click (VR: the trigger) to stand it there. **Hold the click on its handle's grip**, out beside the wheel (VR: grip the handle and pump it, down strokes lifting her), to pump her up until the wheel is clear of the ground (the bottom line says when); click the wheel to lift it off (it is heavy: two hands in VR). A wheel of her size (off another truck, or from the board: heavy wheels for the big trucks, light ones for the Scout) goes on with a click at the hub; the nuts back in; hold the click on the jack again to let her down (VR: the trigger at its handle opens its release valve), and a quick click takes it away (VR: grip its handle and draw it out sideways). Let her down with a wheel off and that corner sits on its brake drum, which won't turn.

**The tyre gauge** (the backpack's eighth tool; desktop **9**): to a wheel's valve on its hub, it reads that tyre. **A perished tyre** goes down again however often it is pumped: pump it up to get home, or change the wheel.

**A jammed gear selector:** the gear lever won't go into any gear. Penetrating oil (3) on the selector, under her on top of the gearbox (crouch at her side), then work the gear lever again and again until it frees. **Brakes rusted on:** she drags; drive her gently to and fro.

**A leaking radiator:** drips under her nose, a wet patch, and the radiator's level keeps falling, fast once she is hot. Change it for a sound one of her size and fill it, or carry water and nurse her home on the WATER gauge.

**Workshop sheets.** On the barn's right-hand wall (on the proving ground, a board beside the workbench) hang eleven printed sheets for the big jobs, step by step with pictures: getting a dead diesel going (the first, nearest the door: batteries, fuel, bleeding the air out, the stop lever, starting spray), an oil change, rebuilding a part (a starter, a radiator, an engine: off, washed, the kit, back on), working the Drover's crane, taking an engine out, putting one in, the gearbox swap, changing a wheel, a wreck onto the Carrier, righting a truck on her side, restoring a panel. Desktop: look at one and click to take it down and read it (click or Q puts it back). VR: walk up and read it.

**An engine swap, by crane.** A worn or seized engine isn't mended out on the hill: she wants another engine, and an engine is far too heavy for hands. It is the **Wetherby Drover's** job, best with two of you:
1. Get at the engine: the Ranger's (and the Surveyor's and Carrier's) needs both bonnet side panels up and the **bonnet top off** (four bolts, the spanner); the cars' bonnet up; the Drover's cab tipped.
2. **The four mounting bolts** low on the sides of the block, with the spanner (2).
3. Bring the Drover's jib over her (the crane box at her tail), let the hook down, take it, and put it on the **lifting eye** on top of the engine (click it; VR: let go of the hook at the eye).
4. **Hoist in.** With any mounting bolt still in, you lift the truck by her engine. With all four out, the engine comes up out of her and hangs on the hook.
5. Slew it away and let it down onto the ground (or onto a truck's load floor). It swings as the jib turns: **the other player steadies and guides it by hand** (desktop: look at it and hold the left button, then move the mouse; VR: grip it and move your hand). It is heavy: a hand only nudges it, so let it settle and swing it with the jib.
6. Once it rests, take the hook off it. A new engine bought on the board is put out on the yard in front of the barn, standing, for the crane: hook it the same way, lift it, swing it over her empty engine bay and **let it down slowly onto her mounts**, guided. It seats when it is lined up eye to eye.
7. The hook off, the four bolts back in, and she starts.

**Or in the workshop, with the Kelso engine crane** (no wrecker needed). Every barn has one, workshop equipment as the panel work stands are: she stands in front of the shelves, beside the work stands, her legs toward the open side. (She is no longer sold on the board.) She is a rolling hand-hydraulic engine crane: two long legs on small wheels, a mast, a boom and a chain block.
- **Moving her:** take her **handle** at the back (desktop: look at the bar and **hold the left click**; VR: **grip** the bar) and walk: she comes with you, turning as a trolley does, at a walking pace (slower with a load hung). Let go and she stands on her brakes. Her legs go **under a truck's front**; her mast stops at the bumper.
- **Working her:** the small box on her mast, facing her handle, has four buttons, held to work (desktop: look at one and hold the left click; VR: press it): **BOOM** up and down (the hand pump and its ram), **CHAIN** up and down. No engine needed.
- **The swap:** open her bonnet and take its top off, take the four engine bolts out, wheel the crane up with her legs under the truck's front and the boom's head over the engine, chain down, put the hook on the engine's lifting eye, then **chain up**: the engine comes up out of her. Wheel the crane back with it hung to draw it clear, and chain it down onto the floor. A new one goes in the same way the other way round: lifted, wheeled over her empty bay, and let down slowly until it seats. She is rated for 2.5 t on her chain; an engine still bolted in, she cannot lift the truck.

**Rebuild kits.** On the shelves' top row: the **starter rebuild kit** (a starter that clicks and will not turn her, or turns her weakly), the **radiator core** (a radiator that leaks), the **engine rebuild kit** (an engine worn or seized). Take the part off her, wash it in the **parts washer** (the steel tank on legs by the bench: hold it there; desktop: look at the washer and hold the click until the line says clean), lay it down in the barn or clamp it on a work stand, then hold the kit at it (desktop: look at the part and hold the click) until it reads 100%. Put it back on her and bolt it in. The **carburettor kit** and **distributor kit** (points and cap) are for petrol engines, and there are none in the yard yet. The **quick patch** (filler) closes small rust holes in a panel, out in the field too (see Restoring a part). The **booster pack**: open her battery locker and let the pack go at it (desktop: carry it, look into the open locker and click); its leads clamp on and she cranks on its power.

## Restoring a part

Rusty panels can be put right, not only replaced. Each part keeps the work done on it, wherever it goes, and shows it:

On desktop, while you hold the click to work a part, your arm **stretches out** like a rubber band and puts the tool on the spot you look at (the brush's bristles, the grinder's disc, the torch, the hammer's face; a can stands a hand's width off to spray), and it springs back into your hand when you let go.

- **The wire brush** (the backpack's last tool, desktop **0**; VR, the last of the tools in the ring): hold it to a panel (desktop: look at it, hold the left button and move over it; VR: the bristles on it and the trigger held) and the rust comes back to **bright bare metal** where it goes. Anywhere, in the field too. Bare metal left alone dulls and **rusts again** in a quarter of an hour or so.
- **Primer and paint** (cans, in your **backpack**, each player's own): anywhere, in the field too. Primer goes on bare metal (grey), paint on primer (her colour, fresh). Rust won't take primer: brush it bare first. The cans never run dry: what you spray is charged as you go (a few pence a second).
- **Choose the paint's colour.** A paint can is tinted her own colour until you change it. In the barn, the **colour card** hangs on the back wall: touch the can to a swatch (VR), or look at a swatch with the can in hand and click (desktop). Anywhere else, with the can in hand: **R** steps it to the next colour, **Shift+R** back (desktop); in VR touch the can with your other hand and pull its trigger. The can's colour is shown on its body. Paint can go over paint of another colour, and a part painted all over keeps the colour most of it was painted.
- **Thick rust** (the dark, crusted scale on an old wreck) the wire brush only scratches: take it off with the **grinder**, then go on grinding to strip the panel back to bright metal.
- **Holes** where a panel has rusted through (ragged, opening out from the worst of the rust as she ages): the edge of a hole is rust, and neither the weld nor filler takes on rust. **Grind it first**: the grinder takes the rust round a hole back to a clean hole in bright metal (left a quarter of an hour, it rusts again). Then the **welder** (the barn's, on the workbench) lays patch panels over them (grey steel with a bright weld bead round each, until primed and painted); a **quick patch** (a tin of filler and patches from the shelves, £9) fills small holes anywhere, in the field too. A panel rusted through too far can't be saved: it wants a new one.
- **The angle grinder** (the barn's) strips rust and paint like the wire brush, faster and wider.
- **The hammer and dolly** (in your backpack) beat dents out where you work them, right down to the bottom of a deep one: work all over a dent and it comes **fully flat**. They crack any primer or paint there back to bare metal, so beat it straight before you paint. **With the hammer in hand, dots show where to hit**: red where a dent is still deep, yellow where it is nearly flat; each goes as that spot is beaten flat, so when none are left the panel is straight. A blow on a dent thuds dull (and knocks hard in a VR hand); on straight metal it rings.
- **You see and hear the work.** The grinder throws sparks and whines (lower as you press it in, coasting down when you let go), the brush scratches and sheds rust dust, the cans hiss a mist of their colour, the welder crackles with a bright arc and spatter, the hammer rings with each blow (and the VR controller knocks in your hand), the filler scrapes. The tools move as they work: the grinder's disc spins, the brush scrubs, the hammer swings.
- **Knocks show.** A hard landing, a roll or a tree at speed dents her where she was hit, and the harder the deeper: a crumpled roof edge, a bent bumper corner, a buckled wing. Bumps, ruts and an ordinary bounce leave nothing (it takes about a metre's drop onto something hard; soft ground forgives more). You hear each one. The dents stay (every player sees the same) until you beat them out with the hammer and dolly, as a wreck's. In VR, while you sit in her, her new dents are drawn when you get out.
- **What it costs**: grinding discs and welding rods and patch steel are charged a few pounds at a time as you work (far less than a new panel); primer, paint and filler come in cans.
- **Painted all over, with no hole left open**, the part is restored: no rust, fresh paint, no holes, and its dents as far as you beat them out.
- **Wheels** rust too: their painted steel is ground, primed and painted as a panel is, on her or taken off (the tyre, studs and hub are left alone). A car's plain unpainted wheel has nothing to do.
- **The order that works:** beat the dents out, grind it all back to bare metal (holes ground clean), weld or fill the holes, prime, paint. Ground bare, a panel is plain bright steel all over, ready for whatever colour you choose.
- Parts on the truck or taken off (bolts out, laid on the ground or the bench) can be worked alike; work on a part goes with it.
- **Work stands.** Two steel stands in the barn's workshop (in front of the back wall, either side of the bench; on the proving ground, in front of the workbench) hold a part up at working height. Carry a part to one and click (VR: let go of it at the clamp). Looking at it, **R** turns it round and **Shift+R** tips it over (VR: grip it and turn your hand), so you can get at every side to brush, weld, beat, prime and paint it, or put a rebuild kit on it. Click it with empty hands to take it off (VR: grip and pull away).
- **Her body** (her cab, and all the metal of hers that never comes off) is worked the same way, on her: the hands call it "the body". Painted over most of it with no hole open, she looks restored, except any part on her not yet done, which keeps its rust until you do it. A truck restored all over looks it from across the yard too.
- **Two can work one truck at once.** Every player has their own wire brush, hammer, primer and paint in their backpack. (Tab shows them with the other tools; put any on a hot bar key.)
- **Mechanical rebuilds.** A worn part off a truck (a starter, a carburettor, a distributor, a radiator, an engine) comes off **grimy**. Carry it to the **parts washer** (the green tank by the workbench) and hold it in: desktop, look at the washer and hold the left button; VR, hold the part in the tank and the trigger. **Fouled plugs** come clean in it too. Then lay the clean part down in the workshop, take its **rebuild kit** from the barn's top shelf (starter: brushes and bushes; carburettor: jets and gaskets; distributor: points and a cap; radiator: a new core; engine: rings, bearings and gaskets) and hold it on the part for the time it takes (8 seconds for a starter, half a minute for an engine): the part is as good as new, the kit used up, for a fraction of a new part's price. A dead coil can't be rebuilt.

**Parts are shared between the trucks by size.** A heavy starter fits every heavy truck (the Ranger, the Surveyor, the Carrier, the Drover), a light one the Scout and the Wayfarer; the same for radiators. A part keeps what is wrong with it wherever it goes: a seized starter put on another truck is still seized.

Add `?fault=batteries`, `?fault=fuel`, `?fault=stop`, `?fault=starter` (seized), `?fault=weakstarter` (worn out), `?fault=water`, `?fault=leak`, `?fault=worn` (low compression), `?fault=seized` (a seized engine), for the Scout `?fault=coil`, `points`, `cap`, `plugs` or `gummed` (a gummed carburettor), and for the running gear `?fault=selector`, `brakes`, `tyre` (a flat), `perished`, `notyre` or `broken`, or `?fault=stripped` (a stripped gearbox) to the address to choose the fault, or `?fault=none` for a truck that will just start.

## You

In VR you see your own hands, in work gloves. Your figure (a mechanic in one of six sets of working clothes, picked for you on your first visit) is what other players would see; there is only one player for now, so to look at it add `?twin=1` to the address: a twin stands in front of you and copies you. `?look=7` (any number) changes your clothes.

**More in VR:** push either stick sideways in the seat to turn yourself a step. On foot you can step in beside the front wheels to lean over the engine, and with the grabbing hands (grip and pull down, hand over hand) climb up onto her bonnet, cab roof or bed.

### Xbox controller (desktop)

Plug it in and use it; the mouse and keys still work. The buttons are for what you need while driving. The things you work once (battery master switch, starter, engine stop knob) are worked as if you reached out to them: look at one with the right stick and press **A**.

Laid out as the driving games are: **Y** gets you in and out (by a door it climbs in; in the seat it lets go of what your hand is on, and with nothing in hand it gets you out); the triggers are the pedals.

| In the cab | | On foot | |
|---|---|---|---|
| Left stick | Steer | Left stick | Walk (push it right over: run) |
| RT / LT | Accelerator / foot brake | Left stick **click** | **Tag** (ping) what you look at, for everyone to see |
| RB / LB (tap) | Gear up / down | Right stick | Look (click: crouch, again to stand) |
| Y | Let go; with nothing in hand, get out | A / B | Pick up and use / put it down where you look |
| B | Handbrake | Y | Get in (by a door) |
| A | Press the switch, or take the lever, you are looking at (hold it for the starter) | X | **Jump** (facing her front wing or bed: up onto it) |
| View | The camera: cab, from behind, round her, fly-past | RB / LB (tap) | Next / last tool |
| Right stick in + RT / LT | Zoom an outside view nearer / further (round her: right stick in and pushed up / down too) | B | Put back what you carry |
| X (hold) | Winch in | View | The view from behind, on and off (right stick held in, with RT / LT: nearer / further) |
| D-pad down (hold) | Winch out | D-pad left / right | (free) |
| D-pad up | High / low range | D-pad up | **Help**: the list of controls, away again |
| D-pad left / right | Four-wheel drive / differential lock | D-pad down | The paper map |
| Menu | **Help**: the list of controls, away again | Menu | The menu: the yard, the old mechanic, settings |
| Right stick | Look (click: look ahead) | | |

**The driving display**: in a view from outside the cab (V, or a controller's View in the seat) a panel in the corner shows the rev counter with your gear, the speed, how far she rolls and pitches, fuel, water, volts (and the tyres on a big truck), and lamps for the master, headlamps, 4WD, diff lock, handbrake, winch and the warnings. In the cab you read her own dials, which now include an **inclinometer**: ROLL and PITCH, a little truck in each that leans as she does, red past 30 and 35 degrees. The menu's Settings can show the display always, or not at all.

**LB is a modifier** (as in Farming Simulator): a quick tap of LB is still gear down (in the cab) or the last tool (on foot); **held**, it turns the other buttons into a second set:

| LB held + | In the cab | On foot |
|---|---|---|
| A (hold) | **The starter** | |
| B | Battery **master switch** | Ask the old mechanic |
| X | **Headlamps** | |
| Y | Engine **stop** knob | |
| RB (hold) | **The horn** | |
| D-pad up / down | Hand throttle up / down | |
| D-pad left / right | **Teleport** to the previous / next free seat | **Teleport** to the previous / next free seat |
| Left / right stick click | A big truck's AIR lever: tyres down / up | |
| Menu | The menu | |

**Teleport**: every seat on the estate stands in a ring: each truck's driver's place, then her passenger's, trucks in order. LB + the D-pad's left and right (the arrow keys on a keyboard) step round it to the previous or next **free** seat (one with nobody in it, not in a trailer, not under her tarpaulin, not in a cab tipped up), and put you straight into it, **from a seat as well as on foot**. Get out with Y, and it carries on from that seat.

**The horn** (LB + RB on a controller, H on the keyboard in the cab, the Horn button on a touchscreen): it sounds only with the master switch on, and on flat batteries it is a weak, flat bleat.

On desktop the mouse wheel zooms the view from behind (V).

## For developers

TypeScript, Vite and Three.js; no physics engine (the truck is its own model, `src/sim/`).

```bash
npm install --legacy-peer-deps
```

```bash
npm run dev
```

```bash
npm test
```

`CLAUDE.md` has the project's rules and a map of the code; `PROGRESS.md` is the record of what was built and why.

# Rescue kit made easier to use: a plan

The owner, 22 Nov 2026: "Hand inventory is ok ... but rescue equipment is still hard to use. Come up with a plan to make it easier to use based on its intended use in the game."

This is a plan only. It is based on reading the code (`app/kitHands.ts`, `App.rigging`, `view/riggingGuide.ts`, `sim/kit.ts`, `CONFIG.kit`), not on a playtest. The owner's own notes on what is hardest should reorder it.

**What does not change:** the physics. Whether a truck comes out is still decided by the model (grip, the line's pull, the anchor, her weight). The changes are all about getting the kit out, rigging it, seeing what it is doing, and putting it back.

## 1. What the kit is for in the game

Every recovery on an estate is one of these:

| Situation | What gets her out | Carried by |
|---|---|---|
| Bogged, wheels spinning | Planks under the spinning wheels; the shovel under a bellied axle; the winch to a tree ahead; a mate's snatch rope | Planks and shovel: most kinds. Rope: most |
| A slope she can't climb | The winch to a tree ahead; the snatch block for a double pull, or to pull round a corner | Strap and block: most kinds |
| On her side | A mate's winch on her roof rail, pulled from her underside's side. A Scout alone: the hand winch to a tree, or the lifting bag on an exhaust | Hand winch and bag: the Scout |
| Dead, to bring home | Towed on a winch cable or rope; or winched up a Carrier's or the Sixty's ramps and strapped down | Wheel straps: the Carrier, the Sixty |

Nearly every one is the same five steps: **take the piece off your truck, put one end on something solid, the other end on the casualty, pull (or drive), take it all back.** That is what the plan makes easy.

## 2. Why it is hard now

1. **Each piece has its own way of working.** The same idea ("put this end on that") is a different action for each piece:

   | Piece | VR, to put it on | Desktop |
   |---|---|---|
   | Strap and block | let go of the grip at the trunk | click the tree |
   | Hand winch body | trigger at the trunk | let go looking at the tree, or click |
   | Hand winch hook, rope ends | trigger at the tow point | click the tow point |
   | Lifting bag | let go on the ground under her | click the ground |
   | Bag hose | trigger at the tailpipe | click the tailpipe |
   | Winch hook (not kit: the App's own code) | hand to the point | click |
   | Wheel strap | let go over the wheel | click the wheel |

   In VR, letting go sometimes attaches and sometimes drops: easy to do the wrong one.
2. **Finding it.** Each piece hangs at its own spot along the truck's side. On desktop you must be within 4.5 m and look within 24 degrees of that spot. The kit is not in the Tab panel or the VR ring, so you can't see what a truck carries without walking round her.
3. **Small targets close together.** A Ranger has seven tow points (two front eyes 1.7 m apart, the rear, a side rail and a roof rail each side). A hook or rope end goes on only within 0.6 m. Which one you are about to use is said only in the bottom line on desktop, and not at all in VR.
4. **Guidance for one rig only.** The rings and flowing dots (the rigging guide) cover the strap and block. They ring the *nearest* tree, not one in line with the way she has to come out. The rope, the hand winch, the bag, righting with a mate's winch and towing have no guide.
5. **You can't tell if it's working.** Nothing shows the line's pull. A strap or rope near its rating gives no warning: you find out when she moves or it parts.
6. **Getting it back is a chore.** Each piece is walked back to its own ring. Some things are refused without a reason (the strap can't be taken while the cable runs through its block, and nothing says so).
7. **Walking back to wind in.** You rig on foot by the casualty, then walk back to the cab or the winch box to wind in, and back again to see what happened.

## 3. The plan: four pieces, each a check-in

### K1: one way to rig (the biggest win)

**Built, change set 224: the aim (`sim/rigAim.ts`), the faint rings on each place an end could go, the names in the hint, the refusals, the VR buzz (the strap, rope, wheel strap and hand winch's sling). Letting go never attaches (I1). Not yet: the lifting bag's hose is not ringed (its exhaust is still found by the look alone). A rigged end is still taken off by a click, as before.**

- **Everything that joins two things has ends:** the winch hook, the strap's loop, the rope's two ends, the hand winch's sling and its hook, the bag's hose, a wheel strap. One rule for all of them:
  - **Carry an end** and every place it can go nearby shows a faint ring. The one it would go on now is bright, with its name ("her roof rail, left side", "the oak, 6 m").
  - **Click (desktop) or trigger (VR) puts it on.** Click or trigger at an end that is already on something takes it off.
  - **VR grip let go, or desktop right click, always just puts it down** on the ground. Letting go never attaches anything. (This changes the strap's, the bag's and the wheel strap's VR habit: the owner should agree to it.)
- **Easier aiming:** a target is chosen by a cone from the hand or reticle, not a 0.6 m ball. Aim at the truck and you get the nearest of her points to where you aimed. A buzz in VR when a target is picked.
- **Every refusal says why**: on the bottom line on desktop, and as a short card by the hand in VR ("the cable runs through this block: take the hook out first").
- Planks and the shovel are laid, not joined. They keep the pale shape that shows where they will go, and use the same click / trigger.
- Checked by: a test of which target is chosen; every rig played on desktop in the headless browser; VR through the emulator.

### K2: getting it off the truck and back

**The owner chose this first (22 Nov 2026: "Getting it out the truck is hard"). The first half is built (change set 185): her kit in the Tab panel and the VR ring, Q puts it back, the click goes to the kit looked at. Not yet: pack up.**

- **Her kit in the Tab panel and the VR ring** when you are within about 6 m of a truck: pictures (made the same way as the inventory's) with how many she has. Pick one and it is in your hands, without hunting for where it hangs. It is still drawn where it hangs, and can still be taken from there.
- **Q (desktop) or B (VR) with kit in hand** puts it back on the nearest of your trucks within reach, else on the ground as now.
- **Pack up** (**built, change set 225**, from the menu only: the hold on her kit is not built): hold a click (or trigger) on her kit, or pick a line on the menu. Every piece of hers within 30 m that is carrying no load comes off what it is on and goes home. A piece under load stays put, and the line says so.

### K3: a guide for every job, and the line shown before it is made

**The line before it is made is built (change set 226): the strap's line from her fairlead to the tree aimed at, a rope's from its hooked end, a hand winch's from its tree. Which tree is built (change set 227: `wayOut`, `inLine`). Not yet: the guide for every job, the printed recovery sheets, the mechanic's recovery advice.**

- **The rigging guide for every rig**, as the strap and block's is now: a ring on the next thing, dots flowing to it, and the step in words. Jobs: winch straight to a tree; double line; round a corner; snatch rope; hand winch; lifting bag; righting a truck with a mate's winch; towing home; strapping down on a deck. Shown only while a piece is in hand or rigged. The words go on the bottom line on desktop, and on a small card on the left wrist in VR.
- **The line before it is made:** carrying an end towards a target, a dotted line shows where the cable, rope or wire will run, so you can see that it clears the bank or goes round the right side of the tree.
- **Which tree:** ring the tree most in line with the way she must come out (ahead of her to drive out; on her underside's side to right her), not just the nearest. (Question 2 below.)
- **Printed sheets** for the recoveries, done like the workshop sheets: "Double line", "Righting a truck", "Snatch rope", "Self-rescue (Scout)". They go in the barn and on each cab's dash. They say how a job is done, never what is wrong.
- **The old mechanic, when asked,** names a method that fits her state: "She's on her axles: dig under them, then planks." "Hook her high, by her roof rail, and pull from her underside's side."

### K4: feeling the pull

- **A line-pull dial** on each winch box and in the cab, reading the model's cable tension, with a mark at the winch's rating, as real winches' load meters have. It is a readout, not a warning. (Question 3.)
- **Strain you can see and hear:** a slack cable sags and a loaded one is drawn straight; a strap or rope creaks louder as it nears its rating; the kinetic rope is drawn stretching; the hand winch's lever clicks harder near its rating. In VR, buzzes that grow with the pull.
- **A wander lead** (optional; question 4): a winch's hand remote on a cable, a real thing. Plug it in at the winch box and wind in or out from anywhere within its length, so you can stand by the casualty and watch her come. The hook's holder is told to stand clear of the line, as in real life.

## 4. Cost and the Quest

- K1 and K3's rings and dots are instanced: one or two draw calls, and none when nothing is in hand. The sheets are one texture each, like the workshop sheets.
- K2 reuses the inventory's pictures.
- K4's dial is one more gauge on a truck that already draws gauges.
- Nothing here touches the simulation's cost. The rules are the same on both tiers.

## 5. Questions for the owner

1. Which part is hardest for you now: finding the kit, rigging it, knowing if it's working, or putting it back? K1 goes first unless you say otherwise.
2. Which tree should the guide ring: the one most in line with the pull (more help), or every usable tree faintly, leaving the choice to you?
3. A line-pull dial on the winch: yes or no?
4. The wander lead (a winch remote on a cable): worth adding?
5. In VR, letting go should only ever drop a piece, never attach it (the strap and the bag attach that way now). Agreed?
6. "The MP bug": which one is it? It isn't in NOTES.md or PROGRESS.md. Say what happens and I'll fix it first, as its own piece.

## 6. Everything you carry, one way (owner, 23 Nov 2026)

The owner moved this here from another session: "I think it should be moved over into rescue equipment usability plan. There might be similar work going on there." **The owner answered its questions on 23 Nov 2026 (6.7); the plan below has his answers in it. Nothing is built yet.**

**The ask, in his words:** "Hand gear and inventory and recovery gear is all still a bit mixed up ... some stuff should be kind of always in your hand, like a hand torch, a screwdriver, a spanner. And then there's a category of things that go in the hand, but you need to sort of load them onto the truck or into your backpack. And then there's a category of bigger things which are used for repairing trucks. So like batteries, carburettor kit ... spare parts, which are another category. And then there's the recovery kit, which is really like the airbag, the rope ... the planks ... There's also the spare parts, which you can order. And then I'd like a more consistent way to be able to store them on the truck or the backpack or whatever is appropriate. And I realize now we've got this weird left click to pick up and to drop and sometimes right click ... So if it's something you can only pick up or drop, you know, using it is dropping it ... Come up with a plan and I'll approve it."

**And the Ranger's bed** (with a picture of the canvas tilt's hoops, the rolled tarpaulin, a coil of rope, a box and a spare wheel lying on the barn floor): "I'm not too sure if this wheel, for example, is something I can use to repair things. I assume not. I think you can keep the tarpaulin and cover, but it should be something that you have to unbolt to take off. And then you can remove the rope, box, and the wheel if they're just decorative, and they should be things that you load up manually."

### 6.1 What there is today

The things you carry were built in four separate systems, at different times, and each grew its own rules:

| System | What is in it | How you take it | How you put it down / away |
|---|---|---|---|
| **Items** (tools and supplies) | the backpack tools (multimeter, spanner, oil can, foot pump, screwdriver, compression gauge, spark tester, tyre gauge, wire brush; one set each); cans of diesel, water and oil; starting spray, primer, paint, patch tin, track links; the five rebuild kits; the booster pack, the batteries, the jack, the welder, the grinder, the hammer | hot-bar keys, the Tab panel, the VR ring behind your head; a click on one lying about | **Q**: into the backpack if it fits, else back to the shelves or at your feet. **Right click**: down where you look. **VR let go**: home, a locker, behind your head, or on the ground under your hand |
| **Recovery kit** | planks, shovel, strap and block, kinetic rope, wheel straps, hand winch, lifting bag | a click on its place on her; since change set 185 also the Tab panel and the VR ring | **Q**: back on her. **Right click**: down where you look. **VR let go**: sometimes ATTACHES it (the strap round a tree, the bag under her), sometimes drops it |
| **Parts** | everything that comes off a truck (doors, panels, wheels, the radiator, the starter, the engine...), spares from the board, and now the generator | a click on it | **Click** at its place: fitted. **Right click** or **Q**: down. **VR let go**: fitted if at its place, else on the ground |
| **The winch hook** | each truck's hook | a click on it | **Right click** or **Q**: down |

What is wrong with that:
- **The same button does different things.** Q packs a tool, puts the kit back on the truck, and drops a part. Right click drops things, but it is also the desktop's look-round button.
- **Letting go in VR** sometimes drops a thing and sometimes attaches it.
- **The categories don't follow use.** The jack, the welder and the booster pack are "items" like a screwdriver; the batteries are an item, not a part, though they fit her battery box; the foot pump rides in the backpack.
- **Where a thing lives is different for each system.** A tool is in your backpack; a supply is in the backpack or a locker; the kit is at its own places on her; a part rides on her bed. There is no one place to see what a truck carries (the Tab panel shows only her recovery kit, since change set 185).
- **On the Ranger's bed, decoration looks like equipment.** Her rope coil, box and spare wheel come off by hand as "parts", but do nothing.

### 6.2 Five categories, by what they are for

| Category | What is in it | Where it lives | Carried |
|---|---|---|---|
| **1. Hand tools** ("the belt") | spanner, screwdriver, multimeter, oil can, foot pump, compression gauge, spark tester, tyre gauge, wire brush, the map, the drone. Each player has their own. (The head torch you already have lights the work: no hand torch.) | On you, always. Never left in the world: let go, a tool goes back on your belt. | One hand; the hot-bar keys and the VR ring |
| **2. Supplies** (used up) | diesel, water and oil cans, starting spray, primer, paint, patch tins, track links, the small rebuild kits | Small ones in your backpack (up to its weight); jerry and water cans in her lockers or on her bed | In the hands; large ones slow you |
| **3. Equipment** (heavy, kept) | the jack, the booster pack, the welder, the grinder, the hammer, the field generator, the battery charger and work lamp (generator stage GE2) | A truck's lockers or bed, or the barn. Never in the backpack. | In the hands, or two hands, or on wheels; slow |
| **4. Parts** | anything that comes off a truck or goes on one: panels, doors, wheels, the radiator, the starter, the engine, **the batteries** (they fit her battery box), the engine rebuild kit; spares ordered from the board | Fitted on a truck, on a bed as cargo, lying on the floor, or on a crane's hook | In the hands; heavy ones two hands or a crane |
| **5. Recovery kit** | planks, shovel, strap and block, kinetic rope, hand winch, lifting bag, wheel straps | At its own places on the truck that carries it | In the hands; rigged in the world |

### 6.3 One way to store and take out

- **Your belt and backpack** (Tab on desktop, behind your head in VR): your hand tools, and the small supplies you carry.
- **"Her stores"** (the Tab panel and the VR ring beside a truck, as change set 185 began for her kit): everything she carries, in one list by category: her recovery kit, what is in her lockers, the equipment and parts on her bed. Take any of it straight into your hands from the list.
- **Putting a thing back** goes where it belongs: a tool on your belt, a supply in your backpack if it fits (else her nearest locker), equipment and kit back on the truck beside you, a part on her bed. If none of those is near, it is set down at your feet.

### 6.4 One set of buttons

**Where you look decides what happens** (the owner: "setting things down on the ground should just happen when you look at the ground. And if you're looking at an appropriate object like a tree or a ring or part of the truck, you get different behavior"). With a thing in your hand, the **left click** (controller A, VR trigger) does what fits where you look:

| You look at (VR: your hand is at) | With a tool or supply | With equipment, a part or kit |
|---|---|---|
| **the ground** | set down there | set down there (a plank lies along your look; a pale copy shows where) |
| **its place on a truck** (a filler, a locker, her bed, a kit ring, a part's place, the battery box) | used there: poured, stowed, worked | stowed or fitted there |
| **a tree, a post, a tow point, an exhaust** | n/a | rigged there (the strap round the tree, the rope's end on the hook) |
| **a part or a bolt of a truck** (with a tool) | the tool's own use (undo the bolt, read the gauge) | n/a |

The prompt always names what the click will do there, and a pale copy (or the ring, for kit) shows where it will go first.

The other buttons:

| What | Desktop | Controller | VR |
|---|---|---|---|
| **Put it away** where it belongs (6.3) | **Q** | **B** | Let go behind your head, or at its place on a truck |
| Look round with a thing in your hand | Right button held: it never drops anything | Right stick | n/a |

In VR, letting go anywhere else sets a thing down where your hand is, and **letting go never attaches anything**: attaching is the trigger at the thing, as K1 proposes for the strap and the bag.

### 6.5 The Ranger's bed

- **Her canvas tilt (hoops and tarpaulin)**: first planned bolted; the owner then told another session it is not useful, and change set 214 leaves it off every truck.
- **Her rope coil, box and spare wheel** stop being part of her drawing:
  - the **spare wheel** becomes a real wheel, a catalogue part that fits her wheel slots, riding on her bed as cargo. You can fit it.
  - the **rope coil and box** go from her drawing (owner: "if they were decoration ... just move them and we can load them on manually"). She already carries a real kinetic rope at her kit's place, and supplies go in her lockers or on her bed by hand.
- **A technical note:** her register place `load` cannot simply be deleted. Every wreck's missing parts are dealt by rolling once per place in order, so removing a place would change every estate's wrecks. It stays in her list, marked as no longer drawn or taken.

### 6.6 Stages, each a check-in

| | Piece | What you test |
|---|---|---|
| **I1** | **Built, change set 199.** **The buttons.** With a thing in hand, the left click does what fits where you look (the ground: set down; a place: stow, fit or use; a tree or tow point: rig); Q puts away; the right button only looks round; the same on the controller; VR let-go never attaches; every prompt says the same words for the same action. | Carry a tool, a can, a plank and a part; set each down by looking at the ground and clicking; put each away with Q; nothing drops on the right button. |
| **I2** | **Built, change set 205** (not yet: the batteries as a real part, and her stores in the VR ring). **The categories and her stores.** Equipment never in the backpack (the foot pump stays on your belt); the batteries become a part fitted in her battery box; "her stores" lists everything a truck carries; put away goes where each belongs. | Load a truck at the barn; empty her from the list out on the estate; put everything back. |
| **I3** | **Built, change set 216.** **The Ranger's bed.** The spare wheel real (change set 216); the tilt, rope coil and box left off every truck (change set 214, the owner to another session). | Fit her spare after a puncture. |
| **I4** | **Built, change set 219.** **The shelves' tags** in the five categories' colours, and the barn's shelves laid out by category. | Find each kind of thing on the shelves by its colour. |

### 6.7 The owner's answers (23 Nov 2026)

1. **Setting a thing down:** "should just happen when you look at the ground", and looking at a tree, a ring or part of the truck gives that thing's action. So the left click does what fits where you look (6.4), and there is no "Q held".
2. **The foot pump:** "it could be like backpack equipment": it stays on your belt.
3. **The Ranger's box and rope coil:** decoration, so they go: "just move them and we can load them on manually".
4. **The batteries:** "make the batteries a part that you fit in the battery box".
5. **A hand torch:** no: "we've got the head torch, forget that".

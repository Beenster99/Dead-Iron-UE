# Loading up for an expedition: a plan

The owner, 18 November 2026: "We'd like the trucks to be able to carry all of the repair equipment that's in the shed at the beginning, and generally loading up the truck and preparing it for an expedition should be like a fun experience ... where you're basically looking at a kind of inventory of things and figuring out what you need to take. And yeah, maybe there should be some limited space. You have to make some choices."

**Status:** the owner's direction (18 Nov 2026, below) changes the plan: **each kind goes out with her own kit**, chosen by the truck, not loaded piece by piece. That is built (change set 94). The barn, the shop and the full renovation are the next stages.

## What there is now

- **One of each supply in the whole world**: one booster pack, one charged pair of batteries, one jerry can, one can of water, one of engine oil, on the workbench. Let go of anywhere but its place on the truck, a thing **goes back to the bench**. So a truck out on the hill cannot carry the jerry can with her: you drive back for it.
- **Your five hand tools** are always in your backpack (multimeter, spanner, oil can, foot pump, screwdriver).
- **The recovery kit** (4 planks, a shovel, the strap and block, the kinetic rope) is always aboard every player's truck, in fixed places, whether you want it or not.
- **Spare parts** (from the parts yard, which never runs out) can already ride on a truck's load floor and weigh on her (change set 73). That is the one thing that loads today, and the pattern to grow from.
- Load floors: the Ranger's bed (2.2 × 2.8 m), the Carrier's deck, the Drover's deck between her lockers, the cars' floors behind the seats; the Surveyor has none (her box body is shut).

## The idea

**Loading is done with your hands, and the "inventory" is a thing in the world you look at, not a menu.** (The standing rule is no menus and part lists; a loading board you read, like a gauge, keeps to it.)

1. **The shed is stocked.** Shelves and racks in and beside the shed hold everything you can take, and never run out: jerry cans of diesel, cans of water and oil, the booster pack, charged batteries, planks, shovels, straps and blocks, kinetic ropes, and the spares already in the parts yard. Later more kit can join them: a spare wheel and jack, air bags, a ground anchor.
2. **You carry each thing to her and put it where it goes.** As you bring it over her bed, a pale outline shows the place it will take, as the pale plank does now. Let go (desktop: click) and it is strapped down there. Each kind has her own places: her bed or deck in a grid, and her racks (planks along the bed sides, cans in holders on her flanks or bumper). Some things go only in certain places: planks on the racks, cans upright.
3. **She has only so much room, and so much payload.** Each thing takes some places and weighs what it weighs. The Ranger's bed might take twelve or so places; the Scout's floor four; the Carrier's deck a great deal, but the deck is also for a casualty. And the weight is felt by her model as cargo already is: heavier, she climbs slower and sinks deeper in the bog. So it is a choice: four planks and the shovel, or the jerry can and the batteries and only two planks?
4. **The loading board.** On the shed wall, and on her dash, a board with her drawn from above: every place on her and what is in it, the payload used against her limit, and what is left. You read it as you load, and on the hill to remember what you brought. Unloading is the same in reverse: take a thing off her bed by hand, and use it there.
5. **Out on the job**, what you brought is what you have. A can used is empty but still aboard; the batteries, once fitted, are gone from the load. What you didn't bring, you drive back for (or call the yard to send another truck).

**Optional, for the game:** supplies could cost money from your earnings (change set 90's pay): a full jerry can £10, a charged pair of batteries £40, planks free. Then a choice has a price as well as a place.

## How it is built, in stages

| | what | the work |
|---|---|---|
| **L1** | **Things in numbers, and carried on her.** Every supply becomes one of many (a shelf never runs out, as the parts yard). A thing let go on her load floor stays there, strapped, weighing on her (the parts' `carried`, `weighCargo`); let go anywhere else it is put back. Used from the truck: take the jerry can off her bed and pour. | the biggest step: the items system (`sim/items.ts`, `toolkit.ts`) goes from one of each to many; tests rewritten to suit |
| **L2** | **Places and limits.** Each kind's load space as places (a grid on her bed, racks, holders); each thing's size and mass; the pale outline where it will go, and "no room" when there is none; her payload limit. The recovery kit joins this: planks and the rest are loaded like everything else, not fixed aboard. | per kind: her places (`works.ts`), drawn racks and holders |
| **L3** | **The loading board.** Her plan from above, what is where, payload used; on the shed wall and on her dash (and a line on the yard's card). | one drawn board per kind, redrawn when the load changes |
| **L4** | **Prices** (if wanted): what each thing costs from your earnings; a full load is a decision. | small |
| **L5** | **More to choose from**: a spare wheel and a jack (with wheels that come off: renovation plan), air bags, a ground anchor. | each its own piece of kit, as the planks were |

**Cost on the Quest.** Things on the load are a few small shapes each, drawn only near; the board is one picture. No new physics: a load is a mass where it sits, as cargo is now.

## Questions for the owner

1. **Limits: space, weight, or both?** Suggested both: space makes the choice, weight makes her feel it.
2. **Should supplies cost money** from your earnings, or be free?
3. **The recovery kit** (planks, shovel, strap, rope): loaded by choice like everything else (suggested), or always aboard as now?
4. **Several of a thing**: may you take two jerry cans, three sets of batteries? (Suggested yes, within the room you have.)
5. **Start with L1 and L2 together** (things carried on her, with places and limits), then the board?

## The owner's direction (18 November 2026)

"It should depend on the [truck]. ... the Tarbert ... should have all of that kit that's in the shed by default. All of the trucks, I think, should have some of the recovery kit ... the idea is you have to kind of choose a combination of trucks to go out with friends. ... the wreckers, because they have the big crane, they shouldn't be able to take out all the kit ... you might want to then co-op up with a wrecker so you can get the truck back on its wheels, and then some other kit in order to get it out of a muddy hole. ... you should be able to repair [a] truck at least enough to get it going. ... the home base should be like a larger farm shed where you can do a full renovation ... a little shop where you can order replacement parts and they just appear on pallets in this barn. ... the game loop is you take your truck. You can take a new one that's fully repaired, or ... a beat up one, or you can fix one up ... you find a truck, you get it running, or ... take the recovery truck if it's missing wheels ... some of them should be repairable. Some of them clearly you need to somehow get it on the back of a truck. And then ... the home base should be the place where you do the full renovation."

So the choice is **which trucks go out together**, each with her kind's kit:

| | the shed's supplies on her | recovery kit |
|---|---|---|
| Tarbert Ranger | all: booster pack, charged batteries, diesel, water, engine oil | all: 4 planks, shovel, strap and block, kinetic rope |
| Carrick Surveyor | none (her box body is shut) | 2 planks, shovel, strap |
| Lomond Carrier | diesel | 2 planks (for her ramps), strap, rope |
| Wetherby Drover | none: the crane is her kit | the strap |
| Lochaber Scout | diesel, water | 2 planks on her roof, shovel, rope |
| Kintail Wayfarer | diesel, water, engine oil | shovel, strap, rope |

(The numbers are `CONFIG.kit.loadout`, to be changed as play shows.)

## The roadmap from here

| | what |
|---|---|
| **Built (94)** | Each kind her own kit, as above; the shed keeps its own on the bench. |
| **Built (101)** | **The barn** (B1, without the pit), **the shop** (B2: trucks in colours and conditions, with their kit or bare; parts new or reconditioned, arriving in the barn), **the shelves** to load a bare truck by hand, and **a new start**: on foot in the barn, no trucks, a budget (the owner, 19 Nov 2026). |
| **B1** | **The home base: a farm barn** in place of the shed: room for trucks inside, the bench and the parts racks in it, and a pit or space to work round a truck. |
| **B2** | **The shop**: a board in the barn to order replacement parts, paid from your earnings; they arrive on pallets in the barn. (The parts yard that never runs out would give way to it.) |
| **B3** | **Choosing what to take out**: built in part (101: bought new, rough or a wreck, in her colour). Still to do: one you have done up yourself, kept from game to game in the browser. |
| **B4** | **Wrecks that can't be driven home**: some found missing wheels or worse, so the Carrier (or the Drover's crane) has to bring them in; wheels that come off (the renovation plan's jack). |
| **B5** | **Full renovation in the barn**: every part off and on, as the renovation plan's later steps. |

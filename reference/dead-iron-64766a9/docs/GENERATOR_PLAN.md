# The field generator: a plan

The owner, 23 Nov 2026: "a new transportable equipment, which is a generator. So this generator is something that requires fuel. It has some parts which can break on it. We may need to repair that in the field. And it should power eventually some power tools, such as a welder. And that welder should plug into the generator as a hand tool ... more designed to put on the trucks."

The owner answered its questions on 23 Nov 2026 (section 7). **GE1 is built (change set 197)**; GE2 is built (change sets 228, 236); GE3 and GE4 are not.

**The small generator (owner, 27 Nov 2026; change set 283):** "a smaller portable generator that fits in the scouts and powers the welder and work light when on the road. The big gen is too complex and I can't start it in VR. The new one should still need fuel but that's all." Built as the second place (`small`) of the same loose-part kind, so everything above that is the big one's power (leads, sockets, breaker, the welder, charger and lamp) is shared: `CONFIG.generator.small` is laid over the big one's numbers (`genSpec`). One button starts it (an electric starter, `GenState.crank`) and stops it; its sump is sealed (no low-oil switch, no oil filler); no cord, decompressor or stop lever; carried by its cage, no wheels. Every Scout goes out with one on her floor (`CONFIG.kit.loadout.scout.smallGen`, `stowSpares`). Its faults (GE3) are not built: fuel is all it asks for.

**The grinder, cordless (owner, 27 Nov 2026; the same change set):** "The grinder can be battery powered and batteries could be changed in the shed or on the generator." It works anywhere on its battery; the battery charges on the bench in the barn or on a running generator's socket (`CONFIG.restore.grinderBattery`).

## 1. What it is for in the game

At the moment the welder and the grinder work **only in the barn** (`sim/restore.ts`, `WORKSHOP`, `inWorkshop`). A wreck out on the estate can only be patched with the quick-patch tin. The generator brings the workshop's power to the wreck:

- **Weld in the field.** Close the holes in a panel, weld a broken part in place, so a wreck can be made fit to drive home instead of being carried.
- **Grind in the field.** Strip rust off a part before patching it.
- **Charge flat batteries in the field.** A battery charger plugged into it is a slower, surer way than the booster pack, which only starts her once.
- **Light the work at night.** A lamp on a stand, plugged into it.

And it is a **machine of its own to keep going**: it needs fuel, it has its own small engine and its own faults, and it can break down far from the barn. It is a small version of what the game already is.

## 2. The machine

An original design in the manner of an ex-army field welder-generator of the 1960s to 1980s: a small single-cylinder air-cooled diesel and an alternator on a tubular frame with lifting handles. No real maker's name or badge.

- **About 90 kg** (proposed; see question 2). More than anyone carries alone (`CONFIG.parts.handMost` is 150 kg for parts, and large things in the hands slow you from 12 kg), so it is moved as heavy things already are:
  - **two people** in VR (one at each end of the frame), or one person dragging it slowly;
  - **a crane's hook** on its lifting eye (the Drover, or any winch's hook used as a hoist);
  - **riding on a truck's load floor**, where it weighs on her like any cargo (`sim/cargo.ts`). It can be **run where it sits on her bed**: its leads reach the work from there.
- **Its panel**, all hands-on, no menus:
  - a fuel tank with its own filler (the jerry can pours in, as into a truck);
  - an oil filler and dipstick (engine oil);
  - a **decompression lever** and a **pull-cord starter**: pull the cord hard in VR; desktop, hold the click and pull the mouse back;
  - a **stop lever**;
  - a **voltmeter** and an **hour meter**;
  - a **breaker** (a push-button that pops out when overloaded);
  - **two sockets**.
- **Leads**: each power tool has its own lead (about 15 m) that plugs into a socket. It is an end that goes on a thing, as the lifting bag's hose goes on an exhaust, so it follows the "one way to rig" rule of the rescue kit plan (K1).

## 3. How it is modelled (physics decides, nothing scripted)

A new `sim/generator.ts`, stepped by the simulation on the host like the kit:

- **The engine**: a flywheel with a governor holding about 3000 rpm, a torque that falls with load, friction, a compression stroke you pull against (the decompression lever lets you spin it up first), fuel burnt by the work done, and an exhaust whose smoke comes from the same rules as the trucks' (`exhaustSmoke`). It fires only with fuel in the line, air through the filter, and compression. Its sound is the pipes model with one cylinder.
- **The alternator**: its voltage follows the revs. A tool drawing power is a drag on the engine, so **welding pulls the revs down** (you hear it labour, the smoke darkens, a lamp plugged into it dims), and too much for too long trips the breaker. A breaker that trips is a thermal model (heat in, heat out), not a timer.
- **The tools**: the welder lays a patch only while its lead is on a socket that is giving volts. Weaker volts make a slower, poorer weld. The grinder turns at the volts it gets. The charger puts charge into a battery at a rate set by the volts.
- **What it is**: one or more world things in `WorldState` (proposed: a new `machines` record, because it has an engine's running state, faults and fuel, which items and kit pieces don't). It is synced to joined players like the rest of the world: co-op from the start.

## 4. What can break, and the field repair

Each fault is data in the fault model (`sim/faults.ts`), shows only through what it does (it is never named), has a line for the old mechanic, and is found with the tools you already carry:

| Fault | What you see and hear | Found with | Field fix |
|---|---|---|---|
| Dry tank | Pulls over freely, never fires | Look in the filler | Pour in diesel |
| Air in the fuel line (after running dry) | Fires, then dies | Its bleed screw, as on the trucks | Bleed it with the spanner |
| Water in the fuel | Runs rough, dies under load | Its glass bowl shows the water | Drain the bowl's tap |
| Choked air filter | Black smoke, labours, won't take the welder | Look at the filter | Knock it clean, or a new one |
| Low oil | The low-oil switch stops it after a few seconds | The dipstick | Engine oil |
| Broken pull cord | The cord comes away in your hand | The cord, by eye | A new cord, screwdriver on the starter's cover |
| Worn alternator brushes | Runs sweetly, the voltmeter reads nothing | The multimeter on a socket | Screwdriver on the brush holder, new brushes |
| Damaged lead | The tool does nothing on one lead, works on the other | The multimeter at the lead's end | A new lead (or tape it: works, but trips the breaker) |
| Breaker tripping | Pops out under load | Its button | Ease the load, let it cool; a weak breaker is a new part |

A worn generator found on the estate (a wreck's, at a depot) can come with several of these. The barn's board sells the spares; the parts washer and rebuild kits (`sim/rebuild.ts`) cover the engine.

## 5. Stages, each a check-in to test

| | Piece | What you test |
|---|---|---|
| **GE1** | **Built, change set 197** (the Drover's own one moved to GE4). **The machine, and running it.** Its shape (two LODs) on a wheeled frame pushed by hand (sinking in soft ground), heavy lifting (two hands in VR, slow on desktop, a crane's hook), on a truck's bed as cargo. Fuel, oil, decompression and the pull-start, the governed engine, its sound and smoke, the voltmeter and hour meter, the stop lever. Sold in the barn; the Drover carries one. | Buy one, load it on a truck, fill it, pull it into life, hear it run, run it dry. |
| **GE2** | **Built: the welder (change set 228), the battery charger and the work lamp (change set 236).** **Power tools from it.** Leads that plug in; the welder working anywhere within a lead's reach of a running generator (the barn's mains stays as now); the engine labouring under the welder, the breaker; the battery charger; a work lamp. (The grinder later.) | Weld a holed door on a wreck out on the estate; charge her flat batteries from it; trip the breaker. |
| **GE3** | **Its faults and the field repair.** The faults above, each found with the tools you carry and mended in the field; spares on the board; the mechanic's lines; a worn generator to find on an estate. | A generator that won't give power: find out why and mend it out on the hill. |
| **GE4** | **Finish.** A printed how-to sheet; which kinds carry one in their kit; co-op check (one runs it, one welds); the light tier's cost checked. | A co-op weld job in the field. |

## 6. What it costs on the Quest

One more small model and one engine stepped only while it runs (asleep otherwise, as idle trucks are), one more voice in the sound mixer while it runs, a lead drawn as the kit's ropes are. No new dependency.

## 7. The owner's answers (23 Nov 2026)

1. **Diesel.** It shares the trucks' jerry can, with the trucks' kind of fuel faults (bleed screw, water in the bowl).
2. **The heavy welder-set**, about 90 to 120 kg. It is lifted by two people or a crane, rides and runs on a truck's bed, and welds anything.
3. **Wheeled, pushed by hand.** A frame with lifting handles at one end and two small wheels at the other: lift the handles and wheel it like a barrow. On firm ground it goes where you push it; in soft ground its narrow wheels sink and it stops, so across a bog it goes on a truck. Physics decides this: its wheels' load on the ground's softness, as for the trucks.
4. **GE2 powers the welder, the battery charger and the work lamp.** The angle grinder stays in the barn for now.

So **GE1** includes the wheeled frame: pushed by hand (VR, both hands on the handles; desktop, take the handles and walk), sinking in soft ground.

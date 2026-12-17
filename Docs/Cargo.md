# Carrying parts

Owner: the "Build recce and job classes" thread (contract plan C3: carrying loose parts out to a job).
Folders: `Source/DeadIron/Sim/Cargo`, `Source/DeadIron/Cargo`, `Data/Cargo`, `SimTest/Cargo`; the
`loadFloor` blocks in `Data/Sim/Vehicles/*.json`. Help topic `carrying-parts`.

Dead Iron's `src/sim/cargo.ts` at 64766a9, ported. A workshop loose part (a wheel, a door, a starter) put on a
load floor takes the room its box takes lying down (its thinnest way up; a part with a lifting eye stands on
its foot), and goes only where it fits: inside her floor and clear of what is there. Asked for where the
player stands, it goes there if it fits, else the nearest place that does (turned a quarter if it fits only
that way), then slid forward and over to the nearer side, so a bed fills from the front. With no clear floor
left it is stacked on what is there (no higher than `high`, mostly over what holds it up); wings, bonnets and
doors nest in one of their family. Taking one from under another lets it down. Its weight is on her where it
lies (`TruckState::Cargo`, `CargoAt`).

## Load floors (`loadFloor` in Data/Sim/Vehicles/<kind>.json)

Design frame, metres: `x` half across, `z` from front to back, `y` floor height, `top` the roof inside (0 or
none: an open bed, where a long part may stick out over the tail by `tail`), `fixed` rooms nothing is put
on, `word` what the prompt calls it. From Dead Iron's specs: the Ranger's bed (her tool chest at the
headboard is fixed; her own crate counts while it is on her), the Carrier's and the Drover's decks, the
floor behind the Scout's and the Wayfarer's seats, the Colossus's bed, the box trailer's floor. The Thane's and
the Surveyor's bodies are shut. The packing's numbers are `Data/Cargo/cargo.json`.

## In Unreal (`Source/DeadIron/Cargo`)

- `UDICargoSubsystem` gives every truck with a load floor a `UDICargoComponent` and every player a
  `UDICargoHands`.
- **J** with a workshop part in your hands, within 1.7 m of a bed or deck's outline or at the trailer's open
  rear doors: `UDICargoHands::ServerStow` and the host lays it (`UDICargoComponent::HostStow`). The part is
  fitted to her (`ADILoosePart::HostStow`, replicated `StowedOn`) and rides with her.
- Taken out as any loose part is picked up (the workshop's hands, left mouse): the host sees it is no longer
  on her, lets down what rested on it and weighs her again.
- The trailer: her kit (UDITrailerComponent) and parts share her floor and her 1200 kg. Each keeps clear of
  the other, and her weight is both.
- The trailer's own J (kit in and out) steps aside while a workshop part is in your hands.

The check is `Tools/recce_test.ps1` (Docs/Severity.md): a door into a Ranger's bed, out again, into the trailer.

## Loose on her (Chaos trucks, 2026-12-08)

The person, 8 Dec 2026 (quality plan Q5): cargo is fully physical; it slides and can fall off unless strapped.
On a truck that is a Chaos body (every truck since the truck physics work, Docs/TruckPhysics.md):

- **A part** put in with J is still placed by the packing above (where it fits, nearest where you stand), then
  left to Chaos: `ADILoosePart::HostStowLoose` (replicated `bLoadLoose`), a body lying on her bed at her bed's
  speed. It counts as on her (`StowedOn`, `Parts()`) until it is picked up or its foot is off her floor for half
  a second (`FDILoadSpace::Holds`), then `HostOffLoad`: it lies where it fell. Where it lies now is what the
  packing goes round. Its weight is on her through the contact, so the sim's `Cargo` leaves it out (`Weigh`).
- **A thing of the kit** put on her floor or roof with the square (`UDICarryHands::ServerLayKitOn`) is laid there
  loose (`HostLayCarried`), not fitted to her.
- **The shed's equipment** put on her (`UDIGearSubsystem::HostRideLoose`): the host simulates it on her and sends
  its pose in her frame, so the others put it there on their copy of her and it rides smoothly with her; off her
  spaces for half a second it lies where it fell.
- `FDILoadSpace::RidesOn` finds a loose thing on her by its foot on her spaces (so a look through her body's
  box reaches it).
- A truck that is not a Chaos body (a hands-off test's `TestGlide`) keeps the old fastened riding.

## Ratchet straps

A hand tool every player carries, endless (Data/Kit/items.json `ratchetStrap`, category `tool`; the person, 16 Dec
2026: "infinite ratchet straps without the need to buy them from the catalogue"). Not sold, never used up. Modelled in Blender (`Tools/tools/blender_hand_tools.py` `ratchetStrap`: a rolled 5 m orange
strap with its zinc ratchet buckle and J hooks; `ratchetBuckle`: the buckle alone, "fitted").

- **Strap down:** a ratchet strap in your hands (hot bar or Tab), look at something loose on a truck's bed, deck
  or roof: **Left mouse** straps it down (`Cargo/DIStrapHands`, `UDICargoComponent::HostStrap`). Nothing is used
  up: you can strap as many loads as you like.
- **Undo:** empty hands, look at a strapped load: **Left mouse** undoes the strap.
- A strap is a Chaos joint between the load's body and her body (`UPhysicsConstraintComponent`, 2 cm and 4
  degrees of give, the load still resting on her bed), breakable at the strap's breaking load (Data/Physics/
  ropes.json `ratchetStrap`, 20 kN): in a roll or a crash it snaps (your own strap is still in hand: they are endless).
- Drawn as the webbing over the load (from her floor beside it, over its top, down the far side) with the
  buckle on the near side (`Cargo/DIStrapLook`, the webbing rope model and the buckle model).
- Its ends are hooked on the space the load stands on (`Gear/DILoadSpace` At its foot): her floor for a floor load,
  her roof or roof rack's edges (the bars) for a roof load; a hand's width (15 cm) out from the load each side,
  never past that space's edges, never above the load's foot (`Sim/Cargo` `StrapAnchors`; SimTest cargo_test, and
  the PC cargo test fails an end hooked more than 8 cm above the load's foot). Never up a side, on a seat, or on
  the roof over a floor load (0.19.0 playtest).
- The straps are replicated on her cargo component (`Straps()`): every machine joins and draws them.
- A strapped load taken some other way (hooked, carried) loses its strap: the strap is put down on her.

The check is `Tools/cargo/cargo_test.ps1` (`-DICargoTest`, `Cargo/DICargoTest.h`): two doors loose in a Ranger's
bed, one strapped, she is shoved at 6 m/s: the loose door slides, the strapped one stays.

## Not done yet

- A truck's tailgate or the Carrier's ramps don't have to be open first.
- Kit (jerry cans, planks) on a truck's bed is still the kit's own placing; parts keep clear of it.
- Straps aren't kept in a save (nor are loose parts on a bed).
- A truck with no load floor (roof only) has no cargo component, so things on its roof can't be strapped yet.

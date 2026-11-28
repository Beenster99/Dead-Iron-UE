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

## Not done yet

- A truck's tailgate or the Carrier's ramps don't have to be open first.
- Kit (jerry cans, planks) on a truck's bed is still the kit's own placing; parts keep clear of it.

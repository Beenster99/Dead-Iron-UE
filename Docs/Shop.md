# The Shed Shop

Where the team spends what contracts pay: parts for every vehicle, kit and tools, and the consumables
that get used up. The plan and its stages (S0 to S5, and Stage SP that makes every part a real part) are
at https://claude.ai/artifact/LdgFMcK8dqnu481eu4hyFB.

**Where it stands:** S0 to S2, and SP1 to SP3 (axles, springs, propeller shafts, and the engine's
injection pump, lift pump, fuel filter, dynamo or alternator and fan come off, go back on and are sold:
Docs/Workshop.md "Running gear" and "The engine's fittings"). The catalogue and its prices are plain C++ with checks; the parts book
is in the shed with its page and its 3D picture; an order is paid from the purse and laid on the
delivery spot at once; what is unused can be sent back; what was delivered is kept in the save.
Consumables that get used up come with S3, so grit, primer and paint are listed but not sold yet.

## The book in the shed (`Source/DeadIron/Shop/`)

- **The prop.** `parts_book` (Tools/shop/make_shop_models.py, `Data/Shop/Models/`): a plywood board on the
  shed's east wall beside the noticeboard, with the parts book open on its shelf, an order pad, and a
  black wall telephone over it. Tagged `DIShopBook` in `Data/Shed/layout.json`. The delivery spot is the
  marker `DIShopDelivery` on the floor west of the truck bay. `Tools/shed/make_layout.py` knows the
  shop's model folder as it knows the upgrades'.
- **Reading it.** `UDIShopHands` (on every player, added by the host's `UDIShopSubsystem`): looking at the
  book within reach, Interact opens it. The noticeboard's **Parts** tab (page order 40) says where the
  book is and opens it too, so it is always reachable from a menu button.
- **The page** (`SDIShopBook`), a paper parts book after Torque Shed's parts computer: three sections
  (Parts, Kit and tools, Consumables); for parts, which vehicle, which group, her left or right side;
  a look-up box that goes through the whole book; the list's order (the book's, cheapest, dearest,
  lightest); only what is sold. The thing picked shows its picture, its number, its price and every
  line of `Catalogue::Details`. A road wheel is one line for all her corners: the page asks which place
  it is for. Everything is a button, for mouse, keyboard or pad.
- **The picture** (`ADIShopPreview`, `DIShopStudio`), after Torque Shed's shop preview and studio: the
  part's own mesh on a turntable 1.5 km over the level, filmed by a scene capture that shows only the
  studio, with every post-process setting its own, a fixed manual exposure, six soft boxes on lighting
  channel 2 and a meter that holds the backdrop at mid grey (so it cannot white out as 0.2.0 did). Drag
  turns and tips it, the wheel zooms, right-click stops the turntable. **On her** shows the whole
  vehicle in plain grey with the part in its own colours. One per local player, hidden and not filming
  when the book is shut. Kit shows its model where it has one (the hand tools); the rest say there is
  no picture yet.
- **Ordering** (`UDIShopSubsystem::HostOrder`, host only): the order slip goes to the host through the
  player's hands (they must be at the book or the noticeboard). The catalogue's rules first (in the
  book, sold, a real place, the purse covers it), then every line must be deliverable in this build,
  then `UDIContractSubsystem::HostCharge`. At most 40 things an order.
- **Delivery, at once.** A part is an `ADILoosePart` of that vehicle kind and place with a new finish, so
  it fits her exactly as one taken off does (`UDITeardownComponent::HostFit`), and can be blasted and
  painted first. Kit and consumables are `ADIKitItem`s, full: diesel is a full jerry can, batteries a
  charged pair. They are laid three by three across the delivery spot. In a level with no spot they are
  laid in front of whoever ordered.
- **Sending back** (`HostSendBack`): anything delivered that still lies within 4 m of the spot as it came
  (a part not worked on, a can not poured from) goes back for all that was paid.
- **The save** (section `shop`): each delivered thing still lying loose, with where it lies. When the
  workshop comes to save every loose part itself, this section should hand over to it, or a load would
  make two of each.
- **Co-op.** The host owns the purse, the order and the goods; guests order from their own machine and see
  the goods arrive. The page and the picture are only on the reader's machine.

Not sold, and why the page says so: the Sixty's axles and springs and the Thane's fan, road wheels and
track plates (neither has parts that come off yet); the hand tools
(every player carries them); grit, primer, paint, top coats, penetrating oil and dispersant (their tools
do not run out until S3: `"later"` and `"laterWhy"` in `Data/Shop/shop.json`).

## The catalogue (`Source/DeadIron/Sim/Shop/Catalogue.*`)

`DeadIronShop::Catalogue::BuildFromFiles("Data")` makes one list of everything for sale from data the
game already has, so nothing is written twice:

| Aisle | From | Notes |
|---|---|---|
| Parts | `Data/Vehicles/<kind>/vehicle.json`, group `part` | One line for each place a part comes off (the workshop's parts register). A kind's road wheels of one weight are one line with several places. |
| Parts, not sold yet | the same file, group `running` | The Sixty's axles and springs, the Thane's fan, road wheels and track plates: they have models, so they are shown. Every other kind's axles, springs and propeller shafts (SP1, `Tools/vehicles/running_gear.py`) and her engine's fittings and fan (SP2 and SP3, `Tools/vehicles/ancillaries.py`) are parts and are sold. |
| Kit and tools | `Data/Kit/items.json`, categories `tool`, `equipment`, `kit` | |
| Consumables | `Data/Shop/shop.json` `consumables` | Diesel, water, oils, grit, primer, a tin for each of the spray gun's 16 colours and 4 top coats. `kit` names the thing it comes as (a jerry can). |

A part added to a vehicle's `vehicle.json` is in the shop by itself. Each `Item` carries what the page
shows: its part number, what it fits and which side, weight and whether it wants both hands or the
crane, its fixings and tool, what must come off first, what it hangs on, whether the bonnet must be open
or the corner jacked, which surfaces take paint, and its model's path. `Details()` gives these as
"Label: value" lines, as Torque Shed's parts computer does.

`List(Filter)` is the page's list: by aisle, vehicle, group, side, a search (every word must be in the
name, number, vehicle, group or use; a search looks along every aisle) and an order (the shop's,
cheapest, dearest, lightest). `Groups()` is the left-hand column with a count each.

## Prices (`Data/Shop/prices.json`)

Whole pounds. A part whose place is one of its kind's `slots` (trailing digits dropped, so `wheel2` is
`wheel`) costs its family variant's price times `scale`; any other part costs its weight times `perKg`,
never less than `least`. Family prices and weights are original Dead Iron's (`CONFIG.catalogue`), and
`scale` (0.25) brings them into line with what contracts pay (60 to 3,000 pounds a job,
`Data/Contracts/types.json`); SimTest checks the two still sit together. Reconditioned and used are
`recon` and `used` of new (S4). Kit prices are in `kit`; consumables carry their own in `shop.json`.

Vehicle prices are still the contract core's (`Data/Contracts/prices.json`) and move here at S5.

## Money

The shop keeps no money. The purse is the contract core's (`UDIContractSubsystem::HostCharge` /
`HostRefund`, Docs/Contracts.md). `Catalogue::Total`, `CanOrder` and `RefundFor` work out a basket's
cost, whether the purse covers it, and what comes back for something put back.

## Checks

`SimTest/Shop/shop_test`: the catalogue builds from the real data; every place in every vehicle's parts
register has a part for sale with a model on disk, a weight and a price; ids and part numbers are
unique; paint tins match the workshop's palette; lists filter, sort and search; a basket adds up to the
pound; a wheel is ordered for a corner; what nothing uses yet is not sold; prices sit with contract pay.

`Tools/shop/make_shop_models.py --check` (CI, the Shed workflow): the parts book's model is what its
generator makes and has no faces that z-fight. `Tools/shed/make_layout.py --check` places it.

`Tools/shop_test.ps1` (`-DIShopTest`, on the PC, two windows, about 3 minutes, hands off): the catalogue
and the book are in the level; the page lists what the catalogue lists; the picture films a door with
the backdrop at its grey and the turntable turning, then the whole Ranger on her; orders are refused
when unsold, unaffordable or for a wrong place, with nothing charged; an order is charged to the pound
and lies by the delivery spot; sent back, all the money returns; the save's text loads back; and the
guest orders from its own machine at the book.

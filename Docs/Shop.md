# The Shed Shop

Where the team spends what contracts pay: parts for every vehicle, kit and tools, and the consumables
that get used up. The plan and its stages (S0 to S5, and Stage SP that makes every part a real part) are
at https://claude.ai/artifact/LdgFMcK8dqnu481eu4hyFB.

**Where it stands:** S0 to S5, and SP1 to SP3 (axles, springs, propeller shafts, and the engine's
injection pump, lift pump, fuel filter, dynamo or alternator and fan come off, go back on and are sold:
Docs/Workshop.md "Running gear" and "The engine's fittings"). The catalogue and its prices are plain C++ with checks; the parts book
is in the shed with its page and its 3D picture; an order is paid from the purse and laid on the
delivery spot at once; what is unused can be sent back; what was delivered is kept in the save.
The sixteen colours and the four top coats are sold, go on the shed's shelf of
supplies and are used up by the spray gun. Blast grit (the person, 2026-11-30) and primer (2026-12-16) are endless and not sold (S3, "The shelf of supplies" below).

## The book in the shed (`Source/DeadIron/Shop/`)

- **The prop.** `parts_book_desk` (Tools/shop/make_shop_models.py, `Data/Shop/Models/`): the parts book
  lying open on a blotter on the office desk under the noticeboard (Docs/Shed.md "The office corner",
  2026-12-09), an order pad, last year's catalogues and a black rotary desk telephone. Tagged `DIShopBook` in
  `Data/Shed/layout.json`. It is clicked on its own shape with 3 cm to spare (`Game/DIAim`, as the radio and the
  CB set beside it are); the old wall book's rule (`Sim/Shop/Aim.h`: a hand's width round it and a cone round
  its middle, so it came before the noticeboard) would take their clicks on a desk. (`parts_book`, the wall
  version, is kept but not placed.) The delivery spot is the
  marker `DIShopDelivery` at the middle of the yellow hatched delivery area painted on the concrete outside the front of the shed (the person, 2026-11-30; `"delivery"` in `Data/Shed/layout.json`, painted by `Tools/shed/bays.py` `delivery_paint` as line decals, the estate laying a `Delivery pad` slab under it). `Tools/shed/make_layout.py` knows the
  shop's model folder as it knows the upgrades'.
- **Reading it.** `UDIShopHands` (on every player, added by the host's `UDIShopSubsystem`): looking at the
  book within reach, Interact opens it. What counts as looking at it is `Sim/Shop/Aim.h` (the person,
  0.7.1: the click was "very fussy and often selects the noticeboard"): a look that passes through the
  book's own box grown 14 cm every side is on the book, and the noticeboard's hands
  (`UDINoticeboardHands`) ask `UDIShopHands::BookLookedAt` and stand back when it answers, so the book
  comes first where the two overlap. A near miss (within about 26 degrees of its middle) still counts
  unless the look passes through the board itself. The book looked at glows gold (`LightBook`, the
  workshop's `M_FitGlow`). Checked by SimTest `shop_test` (every look at the book from within reach, in
  each shed as laid out) and on the PC by `shop_test.ps1`'s `book-click`. It has no page on the noticeboard or in the order book any more (the
  person, 2026-11-30: the board is for contracts only).
- **The page** (`SDIShopBook`), a printed parts book open at two pages (the person, 2026-11-30: like a
  printed manual, a contents page by vehicle and section, drop-downs in place of rows of buttons,
  bigger on the screen with smaller type). It is drawn 1840 x 1040 for a 1920 x 1080 screen and scaled
  down on a smaller window. It opens at its **contents** (`Catalogue::Contents`): a chapter for each
  vehicle with her sections and their page numbers, then the kit and the consumables; a line opens
  the book there. The left page is then a printed parts list (part number, description, weight,
  price), 32 lines to a page with each section under its heading, turned with the buttons at its foot,
  Page Up and Page Down, or the pad's shoulders; its folio is the page the contents give. Three
  **drop-downs** tick several things at once: vehicles, sections, and what is shown (her side, the
  order, only what is sold). The index box goes through the whole book. The right page is the plate:
  the thing picked with its picture, its number, its price and every
  line of `Catalogue::Details`. A road wheel is one line for all her corners: the page asks which place
  it is for. Everything is a button, for mouse, keyboard or pad.
- **The Vehicles chapter** (the person, 2026-11-30: vehicles are ordered from the catalogue, the
  noticeboard shows only contracts; and the condition she comes in is picked when she is ordered, not
  in Settings). The contents' first line, "Vehicles, in four conditions", opens an order sheet
  (`SDIShopBook::OpenVehicles`): the four conditions in words, then a row for each of
  `UDIShedSubsystem::Offers()`. A truck has a button for each of `TradeTuning::Conditions`
  (`Data/Shop/prices.json` "vehicles" "conditions") with its price, `UDIShedSubsystem::PriceIn`; the
  trailer and the crane have one Order button. A press goes to the host through
  `UDIShopHands::ServerOrderVehicle(Kind, Condition)` (the player must be at the book), which ends in
  `UDIShedSubsystem::HostOrderIn`. `UDIShopSubsystem` calls `DIBoardPages::Unpin("vehicles")` on every
  machine, so the board's old Vehicles page is gone.

  | Id | On the sheet | Share of the list price | Body age | Found (`Sim/Fix` condition) |
  |---|---|---|---|---|
  | `new` | New | 1 | 0 | `healthy` |
  | `rough` | Rough runner | 0.75 | 0.6 | `neglected`: stood, low on oil and coolant, no fault dealt |
  | `dead` | Won't run | 0.55 | 0.85 | `random`: one of the yard's faults to find |
  | `wreck` | Wreck | 0.3 | 0.97 | `abandoned`: seized stop, air in the line, a low tank |

  `HostOrderIn` charges her share (`DeadIronShop::VehiclePriceIn`; a game's free first truck is free in
  any condition, and `HostBought` marks it taken; a cut price goes through `HostCharge`), then fits her
  out at that age (`UDIWorkshopSubsystem::HostFitOutAged`) and found in that state
  (`UDIFixSubsystem::HostFitOutAs`; a state her kind can't be found in becomes `random`, or `healthy`
  for a runner). `HostOrderAny(Kind, For, Said, bSecondHand)` stays for the hands-off tests: without
  second-hand it stands her as the yard stands any truck (the list price, `NewTruckAge`, sound); with
  it, the `dead` condition. A truck stood with no condition asked for is sound: Settings > Gameplay >
  "How she's found" and `FDISettings::StartFault` are gone.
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
(every player carries them); penetrating oil and dispersant (the cans every player carries do not run
out yet); the drum of diesel and body filler (nothing uses them up yet: `"later"` and `"laterWhy"` in
`Data/Shop/shop.json`).

## The shelf of supplies (S3: `Source/DeadIron/Sim/Shop/Supplies.*`)

What the paint tools use up is kept in one place for the whole team: the shed's shelf.

- **What is on it.** Each of the 16 colours and each of the 4 top coats (litres).
  A tin of a colour does any finish of that colour. Its names are the ids of the consumables that fill
  it (`paint0`..`paint15`, `coat_clear`...), marked `"shelf": true` in `shop.json`.
- **Buying.** A tin ordered in the book goes straight on the shelf: nothing is laid on the
  delivery spot, and it cannot be sent back. The supplies shelves in the shed show it ("The shelves" below). The book's page says how much is on the shelf now.
- **Using.** A coat on a part takes what the part's size needs: its area (both faces of the
  largest side of its mesh's box, `UDIShopSubsystem::AreaOf`) times a rate. `shop.json` `supplies`:
  0.3 l of paint, 0.15 l of top coat a square metre. A tin of paint sprays four.
  A blast takes nothing: grit is endless (the person, 2026-11-30: "blast grit ... deleted as a concept.
  It's an infinite resource"). Priming takes nothing either: primer is endless (the person, 2026-12-16), and its
  tin always stands on the supplies shelves. `SupplyFor` gives "" for a blast and a prime, and `Check`/`Take` pass them by.
- **Running out.** With too little on the shelf for the part in front of it, the tool will not start
  and its prompt says what is short and to order it in the parts book. The tool's prompt always shows
  what the shelf has of what it uses. What is on the shelf comes off when the part is finished; the
  last of a tin still goes on (two players racing for it both finish).
- **A new game** starts with nothing on the shelf (`supplies.start` is empty): no free supplies (the
  person, 2026-11-29). The first tin of paint is bought from the purse.
- **Where it hooks in.** The shelf is the only store (the blast and paint rooms, which kept no amounts,
  went on 1 Dec 2026). `UDIWorkshopHands::UseSpray` asks `UDIShopSubsystem::SupplyCheck`, and `UDIWorkshopHands::HostFinishJob` calls `HostTakeSupply` once the
  job has gone on, adding what is left to the words said.
- **Co-op and the save.** The host keeps the shelf and sends each player's machine a copy when it
  changes (`UDIShopHands::ClientShelf`). It is in the save's `shop` section as `supply|name|amount`
  lines; a game saved before there was a shelf loads with a new game's.

## The shelves (`Data/Shed/layout.json`, `UDIShopSubsystem::ShelfPlace`)

The person, 2026-11-30: "add shelves into the shed for consumable to be delivered to. Items should be
placeable on these shelves. The current shelves upgrade should be delivered empty (not with objects on it)".

- **Two racks by the parts book**, there from the start (east wall, past the Shelving upgrade's two):
  `delivery shelves` (tags `DIShelf`, `DIShopShelf`, `DIShopShelfFirst`) and `supplies shelves` (`DIShelf`).
  The bin moved along the wall to make room. Every rack in the shed has `"collide": "complex"` (its own
  triangles), so a thing rests on a board and a look lands on one.
- **Deliveries.** A consumable that comes as a thing of the kit (diesel, water, oil, penetrating oil,
  dispersant, batteries) is made as before and then moved by `HostShelve` to the first free place
  `ShelfPlace` finds: the delivery shelves first, then every shown rack tagged `DIShopShelf` (the Shelving
  upgrade's, hidden until bought). A rack's boards are found by tracing down its middle against its own
  triangles; boards over 1.75 m are left, the ones nearest the waist are filled first, in columns along the
  rack, and a place is free when a box the thing's size overlaps nothing there (so a can too tall for a gap
  goes to another board). No room: the delivery spot, as before. Parts and tools always go to the spot.
  The van's radio deliveries go the same way. `HostSendBack` takes what lies by the spot or on a rack.
- **The stock.** Three props stand on the supplies shelves, tagged `DIShopStock_primer`, `_paint`,
  `_coat`. Every machine shows each one (with its collision) while its own copy of the shelf of supplies
  has any of that class (`Shelf::HaveOf`: all the colours together are "paint"), in `ShowStock` whenever
  the shelf changes. They are a picture of the shelf, not things: the amounts are still the shelf's.
- **Putting things on a shelf** is the carry rule's (`FDICarryPlace`, Docs/Gear.md): looking at a prop
  tagged `DIShelf` puts the orange square on the board looked at.
- **The Shelving upgrade** keeps its racks, ladder, crowbar and kit, and lost the 24 boxes, cans and tins
  that stood on the racks.
- **The telephone.** `UDIShopHands::Order` and `OrderVehicle` call `Ring()` on the owner's machine:
  `/Game/Workshop/Sounds/telephone_ring_0` played in 2D (the earpiece: only you hear it). The sound is
  `Data/Sounds/Workshop/telephone_ring_0.wav`, synthesised by `Tools/shop/make_shop_sounds.py` (handset
  click, the old British ringing tone twice, the far end's clunk; CI checks the file is what the script
  makes) and imported by `Tools/ue_build_workshop.py`. The sound check loads it.
- **Checks.** SimTest `shop_test` (stock classes, the layout's tags, nothing standing on the upgrade's
  racks) and `gear_test` (`CanReachShelf`). On the PC, `Tools/shop_test.ps1`: `telephone` (an order from
  the book rings once and the sound is in the build), `stock` (the props follow the shelf), `shelved` (two
  cans of oil ordered are on a rack), `shelf-place` (a can in hand, looking at a board: the square is on
  the shelf and orange, the put-down lays it there, and three seconds later it is still on that board).

## Second-hand parts, stock and selling (S4: `Source/DeadIron/Sim/Shop/Trade.*`)

Original Dead Iron's three grades (CONFIG.shop at 64766a9), with its makers' stock that runs short by
the day and its used parts from Mr Hughes's yard.

- **The day.** The contract book's clock in half hours of play (`trade.daySeconds`), so it is in the
  save and the same on every machine (`UDIShopSubsystem::Day`).
- **Stock.** `Stock(item, grade, day)` is worked out from the part and the day alone. New is in unless
  the makers are out (about 6 days in 100, never two running). A reconditioned one is in about half the
  days, a used one two days in three, one to three of each. What the team buys comes off the day's
  count (`StockNow`; the host sends guests the day's purchases with the shelf). Kit and consumables
  come new only and are always in.
- **How it arrives.** `Condition(item, grade, day)` is the finish it is delivered in, and the page
  shows it before you buy. Reconditioned: sound, a little rust and grime, paint goes straight on. Used:
  rusty and grimy (it wants blasting), and a panel may be rusted through or bent. `Note` says which and
  `Mends` what puts each right: blasting and paint, body filler, the press or ram.
- **Prices.** Reconditioned 45 % and used 25 % of new (`recon`, `used`).
- **Selling.** Loose parts lying within 4 m of the delivery spot can be sold to Mr Hughes, except a
  delivery nobody has touched (that goes back for all it cost). The book's Sell button asks the host
  for his offer (`HostOffer`), shown part by part; pressed again within 30 s it takes it (`HostSell`).
  `SellPrice`: 15 % of new for a good one (4.5 % until the 9 Dec 2026 economy plan), less for rust and holes and for dents and bends
  (`DeadIronRepair::Worth`), never under a penny a kilo of scrap, and always under what a used one
  costs. SimTest holds every vehicle's parts, sold as new, under four fifths of what the noticeboard
  charges for her, so stripping one never pays.
- **Not in S4.** A mechanical part's faults (a worn starter, a blocked filter) do not travel with the
  loose part yet, so second-hand parts differ in bodywork only, and there are no rebuild kits. The
  page's picture shows the part as new whatever grade is picked.

## Second-hand vehicles and ordering by radio (S5)

Tuned by `"vehicles"` in `Data/Shop/prices.json` (read into `TradeTuning`).

- **Second-hand vehicles** became the four conditions on the order sheet ("The Vehicles chapter"
  above): the old second-hand truck is the `dead` condition, and `used`/`usedAge` are its share and
  age (`TradeTuning::VehicleUsed`, `UDIShedSubsystem::UsedPriceOf`). Vehicle prices stay in
  `Data/Contracts/prices.json`; only the shares are here. SimTest holds each vehicle's parts, sold as
  new, under nine tenths of that price, and a wreck's rotten parts under what the wreck costs.
- **Parts by radio.** The CB has a "Parts order" page (`SDIShopRadioPage`, registered through
  `Radio/DIRadioPages.h`): aisles, a vehicle, a search box and up to forty rows, new parts only. The
  order goes to the host through `UDIShopRadio` on the player's controller, which checks the player is
  at a set (`UDIDirectorSubsystem::AtSet`) and calls `HostOrder(..., bByRadio = true)`. That is paid
  for at once and joins the `Due` list; `HostDeliverDue` lays it on the delivery spot (supplies go on
  the shelf) `radioWait` seconds later (600, ten minutes of the contract book's clock) and tells
  everyone the van has been. What cannot be laid down is refunded. What is on order is kept in the
  save (`due|...`).
- **Not in S5.** Vehicles come in their own colour; choosing one is the spray room's job.

## Selling a truck (`Source/DeadIron/Sim/Shop/TruckSale.*`)

The economy plan (9 Dec 2026, approved by the person): a restored truck sells for a share of its
refurbished price set by its real condition, so restoring pays. Tuned by `"sale"` in
`Data/Shop/prices.json` (read into `SaleTuning`).

- **Where.** Your trucks (F2): each of the team's own trucks (tagged `DIOwned`) has a Sell button by
  its name, beside Send away. The first click asks the host what a buyer offers
  (`UDIShedSubsystem::HostSellTruck`, not bTake), said on screen ("A buyer offers 1,840 pounds for the
  Scout: body tidy, runs well."); the second takes it: the purse is paid and the truck goes. Refused,
  as Send away is, while someone sits in it, it hangs on the hoist or is hitched; and for a truck that
  isn't the team's (a customer's, or a call-in's wreck: claiming those is the parked game loop plan).
- **Her value.** The refurbished price is the board's list price for her kind
  (`Data/Contracts/prices.json` "kinds", whatever the free first truck), so a repricing moves the sale
  with it (`UDIShopSubsystem::ListPrice`). Her body: every part the wreck survey counts
  (`UDIWreckSubsystem::HostSaleLook`), scored as the survey scores it (rust, holes, bends, dents,
  grime, a working part's wear and faults), weighed by price new; a part gone from her counts as past
  saving. That score is set against the same parts dealt at each order condition's age (`ScoreAtAge`,
  the best of `seeds` trucks): a truck as worn as the board's rough runner is worth `margin` of the
  rough runner's share, and so on, sound (score 0) worth all of it. Each fault she has now
  (`UDIFixComponent::HostFaults`) takes `perNeed` per point of its Needs, down to `runningFloor`.
  Buyers pay `buyer` (trade, 0.8) of that.
- **Never a money pump.** SimTest/Sale deals every kind in every order condition and checks, at every
  Economy level, that selling her back untouched fetches less than the board charged, and (Fair and
  Hard up) that all her parts sold to Mr Hughes do too; and that a restored wreck sells for well over
  twice what she cost. The shop's hands-off check (`-DIShopTest`) has a buyer offer for each of the
  Ranger's four conditions, none at or over what the board charged, a new one more than a wreck, and
  sells the wreck.

## The catalogue (`Source/DeadIron/Sim/Shop/Catalogue.*`)

`DeadIronShop::Catalogue::BuildFromFiles("Data")` makes one list of everything for sale from data the
game already has, so nothing is written twice:

| Aisle | From | Notes |
|---|---|---|
| Parts | `Data/Vehicles/<kind>/vehicle.json`, group `part` | One line for each place a part comes off (the workshop's parts register). A kind's road wheels of one weight are one line with several places. |
| Parts, not sold yet | the same file, group `running` | The Sixty's axles and springs, the Thane's fan, road wheels and track plates: they have models, so they are shown. Every other kind's axles, springs and propeller shafts (SP1, `Tools/vehicles/running_gear.py`) and her engine's fittings and fan (SP2 and SP3, `Tools/vehicles/ancillaries.py`) are parts and are sold. |
| Kit and tools | `Data/Kit/items.json`, categories `equipment`, `kit`, `tool` (shop.json `kitGroups` order: what can be bought first) and shop.json `shedKit` (`machines`) | |
| Consumables | `Data/Shop/shop.json` `consumables` | Diesel, oils, a tin for each of the spray gun's 16 colours and 4 top coats. `kit` names the thing it comes as (a jerry can). |

A part added to a vehicle's `vehicle.json` is in the shop by itself. Each `Item` carries what the page
shows: its part number, what it fits and which side, weight and whether it wants both hands or the
crane, its fixings and tool, what must come off first, what it hangs on, whether the bonnet must be open
or the corner jacked, which surfaces take paint, and its model's path. `Details()` gives these as
"Label: value" lines, as Torque Shed's parts computer does.

The sections of a vehicle's chapter are `shop.json`'s `groups`, in the book's order: engine and cooling,
fuel system, electrical and lamps, drivetrain, suspension, wheels and tyres, chassis and bumpers, cab,
doors and glass, bonnet wings and grille, body and bed. `Contents(PerPage)` gives the chapters with
their sections, counts and page numbers (the contents are page 1; a chapter starts a new page; a
section's heading takes a line); `PageOf` looks one up.

`List(Filter)` is the page's list, bound as the contents say (a vehicle at a time, her sections in
order): by aisle, vehicles (`Kinds`, several), sections (`Groups`, several), side, a search (every word must be in the
name, number, vehicle, group or use; a search looks along every aisle) and an order (the shop's,
cheapest, dearest, lightest). `Groups()` gives an aisle's sections with a count each.

### The engine crane on the Kit aisle

The engine crane (`kit/engineCrane`, Workshop machines: the Kit chapter's first section, so it opens its first page) is listed on the Kit aisle as well as the Vehicles order sheet, from `Data/Shop/shop.json` `shedKit`. It is not a thing of the kit: its `Stands` names the shed's offer (`crane`), and `UDIShopSubsystem::HostOrder` hands the order to `UDIShedSubsystem::HostOrderIn`, which charges `Data/Contracts/prices.json` `crane` and stands it on clear floor round the truck bay (rings out to 14 m, `DeadIronShed::FloorSpotsNear`, else in front of whoever ordered; one to a shed). A refused order is logged (`shop: ... was refused`). Its plate is drawn from a crane stood for a moment out of sight (`ADIShopPreview::BuildCrane`). It is ordered on its own, never by radio. shop_test checks the two prices match.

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
The shelf: every job the tools can ask for has a pack sold that fills it in the job's unit; a part's
area and what it takes; the words when the shelf is short; the last of a bag still goes on.
The trade: the same day gives the same stock and the same used part; the makers are never out two days
running; a reconditioned part is sound and everything wrong with a used one has a cure; nothing sells
for as much as it costs; no vehicle's parts sell for what she costs, new or second-hand.

`Tools/shop/make_shop_models.py --check` (CI, the Shed workflow): the parts book's model is what its
generator makes and has no faces that z-fight. `Tools/shed/make_layout.py --check` places it.

`Tools/shop_test.ps1` (`-DIShopTest`, on the PC, two windows on the Estate and its own port 17791+, about 5 minutes, hands off): the catalogue
and the book are in the level; the page lists what the catalogue lists; the picture films a door with
the backdrop at its grey and the turntable turning, then the whole Ranger on her; orders are refused
when unsold, unaffordable or for a wrong place, with nothing charged; an order is charged to the pound
and lies by the delivery spot; sent back, all the money returns; the save's text loads back; and the
guest orders from its own machine at the book. The shelf: a tin of red goes on it and
not on the floor, a blast and a prime of the door take nothing, an empty shelf says what colour to
order, the save gives the shelf back, and the guest's machine has the host's tin of red. The trade:
the page puts a used bumper on the slip at the used price; more than Mr Hughes has is refused; a used
bumper arrives as rusty as the page said; an untouched delivery is not offered for; once blasted, his
offer is the catalogue's and the purse is paid it.

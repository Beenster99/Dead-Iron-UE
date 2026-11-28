# The Shed Shop

Where the team spends what contracts pay: parts for every vehicle, kit and tools, and the consumables
that get used up. The plan and its stages (S0 to S5, and Stage SP that makes every part a real part) are
at https://claude.ai/artifact/LdgFMcK8dqnu481eu4hyFB.

**Where it stands:** S0. The catalogue and its prices exist as plain C++ with checks. There is no page
in the game yet (S1) and nothing can be bought yet (S2).

## The catalogue (`Source/DeadIron/Sim/Shop/Catalogue.*`)

`DeadIronShop::Catalogue::BuildFromFiles("Data")` makes one list of everything for sale from data the
game already has, so nothing is written twice:

| Aisle | From | Notes |
|---|---|---|
| Parts | `Data/Vehicles/<kind>/vehicle.json`, group `part` | One line for each place a part comes off (the workshop's parts register). A kind's road wheels of one weight are one line with several places. |
| Parts, not sold yet | the same file, group `running` | Axles, springs, shafts, fans: they have models, so they are shown, and are sold once they come off a truck (Stage SP). |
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
pound; prices sit with contract pay.

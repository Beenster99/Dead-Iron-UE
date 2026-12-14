# Restore or break (game loop stage L3)

Stage L3 of [the game loop plan](Loop.md): the big parts of a truck are scarce, a surveyed wreck gets a
three-way verdict, parts kept off trucks are your stores, and other yards trade big parts with you over
the CB. Nothing is impossible: a part the makers have none of can be ordered in, it only takes longer
and costs more.

## Scarce big parts (`Sim/Loop/Scarcity.h`, `Data/Loop/scarcity.json`)

- A part is **big** if its place is an engine, cylinder head, gearbox, axle, transfer box or glass
  (`big.places`), or it is in the cab, doors, front or body groups and weighs at least `groupMinKg`.
  Mirrors, lamps, wheels, bulbs, loads and upgrades are never big.
- Each kind of truck has a **rarity**: common, uncommon, rare or findOnly. `Data/Vehicles/kinds.json`
  (the find vehicles' file) wins over `scarcity.json`'s `kinds`; a kind in neither is `unknownKind`.
- A big part of a scarce kind is in stock new only on some days (`newIn`, rolled per part per day, the
  same on every machine), reconditioned and used ones turn up less often (`reconBy`, `usedBy`), and it
  costs `premium` times its list price. Common kinds are untouched.
- When it is not in, the parts book (shelf and CB order page) offers **Order it in**: the same price, on
  the parts van after `orderDays` game days. The part's card shows a "Supply:" line.
- Mr Hughes buys parts back on the list price, never the premium (no buy-and-sell-back profit).

## The three-way verdict (`Sim/Loop/Verdict.h`)

A wreck's survey ends with three lines and advice: **Restore it** (parts and supplies to put every part
right, by grade, against what it sells for restored), **Break it for parts** (the big parts worth keeping,
valued higher if one of your trucks needs them, plus the stripped shell as scrap by weight) and **Sell it
as found** (the trade offer). The best wins; anything within `margin` goes restore, then break, then sell.
The player chooses: breaking is ordinary stripping, part by part, and the shell sells through the usual
two-click Sell on the trucks list (F2).

## Stores (`Sim/Loop/Stores.h`, `Loop/DIStoresSubsystem`)

- Every used loose part lying within `stores.yardM` of the shed is in your stores. New parts still in
  their wrapping are not.
- The parts book shows, for each part, "In your stores: N, the best X" and "Wanted by: your Ranger (2)"
  (owned trucks missing that place).
- Loose parts lying in the yard are now saved (section `stores`) with their tags, so a save keeps the
  stores and each part's history.
- Every machine counts the stores itself from the replicated loose parts, so a friend sees the same.

## Wants on the CB (`Sim/Loop/Wants.h`, `Loop/SDIWantsPage`)

The CB page **Parts wanted** (the despatcher is on hold, so it uses the existing CB text calls):

- **Yards wanting parts:** every `wants.every` days other yards may call for a big part of a kind you know
  (`chance` for each of `most` slots), and a want stays open `open` days. Each asks for a grade (Do
  nothing, Clean up or Repair) or better; a part off a truck in your stores that good sells to them for
  `pay` (by that grade) times its new price, and their lorry collects it.
- **Ask around:** pick a kind and a big part; someone calls when they find one (`findDays` by rarity),
  holds it `hold` days, and it costs `offer` times new, on the parts van as used. At most 4 asks at once.
  A part bought this way can't be sold on to a want (only parts off trucks can).

## Checks

- `SimTest/Loop/restore_break_test.cpp`: rarity, stock rolls, premium, order-in, verdict choices and
  margin order, stores lines, wants determinism and save lines.
- `-DIStoresTest` / `Tools/stores_test.ps1` (host and guest): scarce refusal and order-in, Ranger wreck
  verdict, own truck's need, breaking into stores, selling to a want, asking around, save and load, fitting
  the salvaged gearbox and driving; the guest sees the same stores and ask.

## Not done yet

- Shared parts across kinds (a few items fitting several trucks) are not in: parts fit their own kind.
- Stores have no shelf tags of their own: a part counts wherever it lies in the yard.
- The CB calls are text; the AI despatcher will voice them when it comes off hold.

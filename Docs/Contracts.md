# Contracts

Owner: the contract thread ("Contract system"). Folders: `Source/DeadIron/Sim/Contracts/` (plain C++),
`Source/DeadIron/Contracts/` (Unreal), `Data/Contracts/`, `SimTest/Contracts/`, `Tools/contract_test.ps1`,
and `Source/DeadIron/Shed/DIBoardPages.*` (the noticeboard's pages, shared with the shed).
Plan: <https://claude.ai/artifact/ByY2zcbK8E9K86EbdWKPDD> (stages C0 to C5). This page is stage C0: the
board, the two clocks, pay, the purse, reputation and tiers.

## What the player gets

Paid work for the team. The estate's troubles go up as **cards on the shed's noticeboard**, on its
Contracts page. Anyone takes a card and the job is the whole team's. The game sees for itself when the
work is done and pays into **one purse** everybody shares. The purse buys vehicles at the board (the
no truck is free: every game starts with a rough Scout and the Economy level's start money), and it is what the shed's upgrades and the shop's parts are bought with.

- **Two clocks.** A card stays on the board for a time, then somebody else has the work. Once taken
  there is a time to finish. Done early pays up to 20% more; past its time it pays less by the minute,
  down to half; past one and a half times its clock the work is lost and reputation with it.
- **Tiers.** Five tiers of work. Each contract done adds reputation, and reputation opens the next tier.
- **On screen.** What is paid or spent is said in the band of prompts above the hot bar. The top left
  used to list the purse and what the team has on; the person had it taken off (2026-11-30: "please
  remove the tiny notes in the top left corner except for FPS").
- **Co-op.** The host holds the contracts; every player sees the same cards, clocks and purse.
- **Saved** with the game.

Work will reach the team three ways (the plan): the noticeboard, CB radio call-ins and chance
encounters. All three post through the same door (`HostPost`), so they share the list, the clocks and
the purse. The CB, the job director and encounters are other threads' stages.

## Plain C++ (`Sim/Contracts`, namespace `DeadIronContracts`)

| File | What |
|---|---|
| `Contracts.h/.cpp` | `Offer` (type, source, tier, words, place or `Wedge`, pay, `BoardSeconds`, `WorkSeconds`, `Goals`), `Contract`, `Book` (the host's whole state: `Post`, `Take`, `Withdraw`, `GiveUp`, `Amend`, `Step`, `Charge`, `Refund`, `Award`, reputation and `TierOpen`, `Save`/`Load` as JSON text), `PayFor`, `Tuning`, `TypeDef`, and the words (`TimeLeft`, `Pounds`, `Compass`, `Roughly`, `Describe`, `BearingTo`, `Inside`) |
| `Fixed.h/.cpp` | A map's own cards (`ReadFixed`) and the board's prices (`Prices`, `PriceNow`) |

Times are seconds of play on the book's own clock (`Book::Clock`, advanced by the host each frame and
saved), not the weather's clock: a job takes as long to do whatever the day length, and Dead Iron's
30 minute day would make a three hour job under four minutes. Places
are sim metres (x east, z south). Money is whole pounds.

A contract is done when **all its goals hold together**, checked by the world through `IFacts`:

| Goal kind | Holds when |
|---|---|
| `running`, `upright`, `stopped` | The truck tagged `Who` is so |
| `at` | She is upright and stopped within `R` m of (`X`, `Z`) |
| `home` | She is upright, stopped, engine off, within 30 m (or `R`) of the truck bay |
| `found` | Any player has come within `R` m (35 by default) of her; it stays true |
| `custom` | Whoever registered `SetCustomFacts(Arg)` says so. The map's own cards use `recoveryJob`: Recovery's own check that the job's truck is recovered |
| `fixed`, `delivered` | Whoever registers those keys (the fix and trailer areas, later stages) |

## Data (`Data/Contracts`)

| File | What |
|---|---|
| `types.json` | The 22 kinds of contract in five tiers (the tank recovery went with the Thane, 14 Dec 2026), with the diesel conversion and "Find what's wrong" (`diagnose`, Docs/Diagnosis.md D6): name, words, pay, `boardMinutes`, `workMinutes` (minutes of play), and `partsAtBook` where the customer pays for parts on top of the labour (the diesel conversion: the kit's new list price times the level's prices, `Tuning::PartsShare`, paid in full however late, its own ledger line). A poster starts an offer from a row with `FromType` (the director adds the parts' price from the parts book, `Catalogue::ListTotal`) |
| `tuning.json` | Early bonus, late floor, when work is lost, reputation per tier, the reputation each tier opens at, how many the team may hold (4), the starting purse |
| `prices.json` | What the board charges for each kind of vehicle and the crane; `firstFree` |
| `estate_board.json` | The estate's own three cards: the recovery jobs of `Data/Recovery/estate_jobs.json` (bogged by the ford track, over the edge, dead below the high top), up whatever the reputation and until taken |

## Unreal (`Source/DeadIron/Contracts`)

| Class | What |
|---|---|
| `UDIContractSubsystem` | Host: the `Book`, stepped twice a second against the world; posts the map's own cards once its recovery jobs stand; the save section `contracts`. Host calls: `HostPost`, `HostTake`, `HostWithdraw`, `HostGiveUp`, `HostAmend`, `HostCharge`, `HostRefund`, `HostAward`, `HostTagTruck`, `SetCustomFacts`, `HostBought`. Every machine: `Purse`, `Reputation`, `TierOpen`, `Contracts`, `Find`, `Now`, `PriceOf`, `OnChanged`, `OnPaid`; draws the list at the top left |
| `ADIContractState` | What every machine sees, replicated: purse, reputation, tier, the clock, the contracts. A CB call's true place is never sent, only its wedge. `MulticastPaid` carries the paid and spent lines |
| `SDIContractsPage` | The board's panel: a pinned note for each contract on offer (pick it to take it) and each the team has on, then what lately ended |
| `ADIContractPinboard` | The notes pinned to the board in the world, one per contract on offer or taken (`Sim/Contracts/Pinboard` lays them out) |
| `ADIContractTest` | The co-op check |

## The Economy setting

The benchmark (approved by the person, 9 Dec 2026, in the doc "Dead Iron UE: game economy analysis"): a
pound in the game is a 1980 British pound, and an hour of play is about one working day. Tools and kit,
parts (60% of Dead Iron's list, in line with 1980 exchange prices), fuel and supplies, trucks (ex-army
surplus, refurbished: Scout £2,400 to Thane £15,000; runner 50%, won't run 25%, wreck 8%), the engine
crane (£150) and the shed upgrades all sit on that one scale. Job pay already did.

Settings > Gameplay > **Economy** (beside the Weather) picks a new game's level; a game keeps the level it
began on (a Book Award `economy:<id>`, so it is in the save; a game from before plays on Fair). Every lever
is one number in `Data/Contracts/economy.json` (`Sim/Contracts/Economy.h`):

| Lever | Flush | Fair | Hard up |
|---|---|---|---|
| Start money | £1,000 | £500 | £250 |
| Start Scout | rough runner, no fault | rough runner, one small fault | won't run |
| Contract pay | 125% | 100% | 80% |
| Everything bought | 85% | 100% | 115% |
| Fuel, on top | as above | as above | double |
| Mr Hughes for a part | 115% of the base | base | 67% |
| A restored truck's sale | 105% | 100% | 90% |
| Second-hand parts in | 1.4x as often | as now | half as often |
| Late pay falls to | 70% | 50% | 30% |
| Yard rent | none | none | £120 every 7 hours of play |
| Parts book, manuals, fault board | as discovered | as discovered | as discovered |

A new game (`UDISaveGames` once the level is up) calls `UDIContractSubsystem::HostBeginNewGame`: the book
begins on the level (`Book::Begin`: its start money; cards already on the board repriced), and the Scout
is stood free by `UDIShedSubsystem::HostStandStart` (Award `startScout`). Prices go through
`UDIContractSubsystem::Dear` (trucks, the tyre changer), `Catalogue::Reprice` (the parts book) and
`FCatalogue::Reprice` (shed upgrades); a guest reprices when the host's level arrives on
`ADIContractState::Economy`. Rent is taken in `Book::Step`; what the purse can't cover is let go.
On every level the parts book, the manual shelf and the fault board show only the kinds the team has
discovered (`booksNeedDiscovery`; the person chose every level on 9 Dec 2026): see Docs/Discovery.md.

SimTest `economy_test` checks the scale, the levels and scripted careers (restore, buy runners, buy
refurbished) on every level.

## The board is for contracts

The person, 30 Nov: "only contracts are available on the noticeboard", and its pinned notes are to be
the current contracts. So:

- **The pinned notes** (`Sim/Contracts/Pinboard`, drawn by `Contracts/ADIContractPinboard`). The board's
  model is a bare cork (`Tools/shed/make_shed_models.py`). On every machine the contract subsystem stands
  one `ADIContractPinboard` on each actor tagged `DINoticeboard`; it pins one note for each contract on
  offer or taken, and nothing else. A printed sheet is work that came to the board, a yellow slip is a
  message taken down from the CB or a job come upon. Each note has the title, pay and tier, who and
  where (a CB job's wedge in words), the brief, the time to do it and how long it stays up; a taken one
  is stamped TAKEN in red and counts down, and says LATE in red past its time. A note keeps its place
  (5 by 3 on the 1.10 x 0.80 m cork) while its contract lives; with more than fifteen, taken jobs get a
  place first and the rest wait. Redrawn when the list changes and every half minute. The board's facing
  is read off its mesh (thin front to back, its back at its origin), as `ue_shed.py` reads the
  importer's frame. The sheet, the slip and the pin are the shed's own models (`note_sheet`, `note_slip`, `note_pin` in
  `Tools/shed/make_shed_models.py`, imported by `ue_shed.py` though never placed; never the engine's
  shapes, which the release's props check fails). Text is `UTextRenderComponent`; nothing collides.
- **The panel** (`Shed/SDINoticeboard`) at the board shows the contracts and nothing else, drawn as the
  same notes (`SDIContractsPage`): pick a note to take it. No tabs.
- **The order book** holds every other page. It is a ledger on a shelf under the board (`order_book`,
  our own model, tagged `DIOrderBook`; `UDIShedSubsystem::Books()`), read with Interact
  (`UDINoticeboardHands::OpenBook`): the same panel, headed THE ORDER BOOK, with a tab for each page registered in `Shed/DIBoardPages.h` but the contracts
  (Reports, Upgrades). Nobody's page changed: registering is as it was. Looking between
  the board and the book, the hands take the one the eyes are more squarely on. `HostNearBoard()` is
  true near either.
- **Vehicles and parts** are ordered from the shop catalogue (the person's choice, 30 Nov; Docs/Shop.md
  "The Vehicles chapter"): the shop registers no page and calls `DIBoardPages::Unpin("vehicles")`. Upgrades and Reports stay in the order book. When the book holds
  no pages it gives no prompt.
- **A level dressed before the order book came in** (no `DIOrderBook` actor) keeps every page on the
  board as tabs behind the contracts, so nothing is out of reach until `Tools/shed/ue_shed.py` is run.
- Taking a card goes to the host through `UDINoticeboardHands::TakeContract` (checked within 6 m of a
  board for a board card).

Ordering a vehicle (`UDIShedSubsystem::HostOrderAny`) asks `PriceOf` first and refuses, in words, when
the purse can't cover it; `HostBought` takes the money or uses up the free truck. Hands-off test runs
are charged nothing, except the contracts' own check. A truck is ordered in one of four conditions
(`HostOrderIn`, `PriceIn`: each a share of `PriceOf` set in `Data/Shop/prices.json`, Docs/Shop.md "The
Vehicles chapter"); a cut price is charged through `HostCharge`, and the free first truck is free in any
of them.

Where the jobs are contracts (the estate) the contracts' list stands in for recovery's own "Recovery
jobs" list; the proving ground keeps recovery's.

## The check

```
powershell -ExecutionPolicy Bypass -File Tools\contract_test.ps1 -Editor "<UnrealEditor.exe>"
```

Two copies on one PC, in the yard (it needs its noticeboard: `Tools/shed/ue_shed.py`). Host passes:
`contract:joined`, `board-page`, `order-book` (the ledger is under the board and holds the other
pages), `tiers` (a tier 3 card refused), `start` (a new game's purse and Scout), `cant-afford`,
`posted`, `guest-took` (the guest took the card at the board from its own machine), `pinned` (the
board in the shed has a note for that card, with its title, stamped TAKEN), `paid` (nothing
before the work is done, then the pay with the early bonus, the purse and reputation), `bought` (the
purse buys a trailer), `saved`, `host-done`. Guest passes: `guest-asked`, `guest-saw-pay`,
`guest-banner`, `guest-told`, `guest-done`. Ends `CONTRACT TEST: PASS` or `FAILED`.

`SimTest/Contracts` (93 checks, on GitHub for every change) covers the rules and the real data files:
pay against the clock, the board's clock, late and lost, the purse, tiers, another clue, save and load,
the words, and that every card is a real recovery job and every vehicle has a price.

## Not yet (later stages of the plan)

The CB radio, the job director and the paper map (C1); chance encounters (C2); job classes, scout
reports and carried parts (C3); deck winching and the crane hook (C4); whole-team contracts (C5). The
shed's upgrades and the shop spend from this purse and are their own threads'. The trucks of ended
contracts are not driven away yet. A loaded game gets its contracts and purse back, but trucks are not
saved yet by anyone, so a taken recovery job's truck is back where she lay.

## Settings > Debug

"Max my money" and "Max my rep" (`HostMaxPurse`, `HostMaxReputation`) hold for the rest of that run of
the game: the ask is remembered, applied again to any book loaded from a save or made for a new game or
map afterwards (`ApplyDebugAsks`), and the game is saved at once. Without that, a save loaded after the
button put the purse back (0.5.0: the parts book said £0 after "Max my money").

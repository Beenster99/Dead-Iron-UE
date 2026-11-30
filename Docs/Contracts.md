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
first truck of a game is free), and it is what the shed's upgrades and the shop's parts are bought with.

- **Two clocks.** A card stays on the board for a time, then somebody else has the work. Once taken
  there is a time to finish. Done early pays up to 20% more; past its time it pays less by the minute,
  down to half; past one and a half times its clock the work is lost and reputation with it.
- **Tiers.** Five tiers of work. Each contract done adds reputation, and reputation opens the next tier.
- **On screen.** The purse and what the team has on, each with its time left, at the top left. What is
  paid or spent is said in the band of prompts above the hot bar.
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
saved), not the weather's clock: a job takes as long to do whatever the day length, and the default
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
| `types.json` | The 23 kinds of contract in five tiers: name, words, pay, `boardMinutes`, `workMinutes` (minutes of play). A poster starts an offer from a row with `FromType` |
| `tuning.json` | Early bonus, late floor, when work is lost, reputation per tier, the reputation each tier opens at, how many the team may hold (4), the starting purse |
| `prices.json` | What the board charges for each kind of vehicle and the crane; `firstFree` |
| `estate_board.json` | The estate's own three cards: the recovery jobs of `Data/Recovery/estate_jobs.json` (bogged by the ford track, over the edge, dead below the high top), up whatever the reputation and until taken |

## Unreal (`Source/DeadIron/Contracts`)

| Class | What |
|---|---|
| `UDIContractSubsystem` | Host: the `Book`, stepped twice a second against the world; posts the map's own cards once its recovery jobs stand; the save section `contracts`. Host calls: `HostPost`, `HostTake`, `HostWithdraw`, `HostGiveUp`, `HostAmend`, `HostCharge`, `HostRefund`, `HostAward`, `HostTagTruck`, `SetCustomFacts`, `HostBought`. Every machine: `Purse`, `Reputation`, `TierOpen`, `Contracts`, `Find`, `Now`, `PriceOf`, `OnChanged`, `OnPaid`; draws the list at the top left |
| `ADIContractState` | What every machine sees, replicated: purse, reputation, tier, the clock, the contracts. A CB call's true place is never sent, only its wedge. `MulticastPaid` carries the paid and spent lines |
| `SDIContractsPage` | The board's Contracts page: on offer (a button each), what the team has on, lately ended |
| `ADIContractTest` | The co-op check |

The noticeboard (`Shed/SDINoticeboard`) is now tabbed. `Shed/DIBoardPages.h` is the registry: an area
registers a page (id, title, order, a function that makes its widget) from its world subsystem on every
machine. Vehicles is the board's own page (order 10) and shows each price; Contracts is 20; Upgrades 30
and Parts 40 are other threads'. The purse shows at the top of every page. Taking a card goes to the
host through `UDINoticeboardHands::TakeContract` (checked within 6 m of a board for a board card).

Ordering a vehicle (`UDIShedSubsystem::HostOrderAny`) asks `PriceOf` first and refuses, in words, when
the purse can't cover it; `HostBought` takes the money or uses up the free truck. Hands-off test runs
are charged nothing, except the contracts' own check. A truck can also be ordered second-hand
(`HostOrderAny(..., bSecondHand)`, `UsedPriceOf`: a share of `PriceOf` set in `Data/Shop/prices.json`,
Docs/Shop.md), charged through `HostCharge`; the free first truck is never second-hand.

Where the jobs are contracts (the estate) the contracts' list stands in for recovery's own "Recovery
jobs" list; the proving ground keeps recovery's.

## The check

```
powershell -ExecutionPolicy Bypass -File Tools\contract_test.ps1 -Editor "<UnrealEditor.exe>"
```

Two copies on one PC, in the yard (it needs its noticeboard: `Tools/shed/ue_shed.py`). Host passes:
`contract:joined`, `board-page`, `tiers` (a tier 3 card refused), `first-truck-free`, `cant-afford`,
`posted`, `guest-took` (the guest took the card at the board from its own machine), `paid` (nothing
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

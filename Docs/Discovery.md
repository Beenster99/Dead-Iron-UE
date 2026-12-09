# The book shows only what you have discovered

New vehicles plan stage N0b (the person, 8 Dec 2026: "it helps to make discovery worth it"; every
Economy level, chosen 9 Dec 2026). Plan doc: "Dead Iron UE: new vehicles research and plan".

## The rule

A kind of vehicle is in the **parts book** (its chapter, its parts, the Vehicles drop-down, the radio
order page), its **workshop manual** is on the shelf and its **chart** is read on the fault-finding board
only once the team has **discovered** it. Kit, tools, consumables and vehicle upgrades are always in the
book. A new game starts knowing the Scout alone.

A kind is discovered when the team:

| How | Where in code | Said on screen |
|---|---|---|
| starts with it (the start Scout) | `UDIContractSubsystem::HostBeginNewGame` | no |
| buys one (order sheet or noticeboard: its papers come with it) | `UDIShedSubsystem` stand, `UDIContractSubsystem::HostBought` | no (the purse's line stays up) |
| owns one (a game saved before the rule) | `UDIContractSubsystem::HostDiscoverFromYard`, once a second | no |
| surveys a wreck of one with the clipboard, far enough for advice | `UDIWreckSubsystem::HostSurvey` | yes |
| has one in a shed bay (a customer's truck too: the board is about to read it) | `HostDiscoverFromYard` | yes |

"Said on screen" is `ADIContractState::MulticastFound`: "New to the yard: the Ranger. Its section is in the
parts book, its manual on the shelf and its chart on the fault board", on every machine. (The despatcher
is on hold; when it lands it can say this over the CB instead.)

The order sheet still sells every truck by name (assumption told to the person 9 Dec 2026): the board has
to name what it sells, and buying one is how it is discovered. New find vehicles (N5) are never on it.

## Where it lives

* `Data/Contracts/economy.json` `booksNeedDiscovery` per level (true on all three). The old
  `manualsNeedSurvey` key is still read as a fallback.
* `UDIContractSubsystem::Discovered` (the book's `surveyed:<kind>` Awards, sent to guests as
  `ADIContractState::SurveyedKinds`), `Known` (discovered, or the level shows everything, or a hands-off
  test run other than the contracts check), `HostMarkSurveyed`.
* `DeadIronShop::Catalogue::Hide` / `ShownKinds`: undiscovered kinds' parts are left out of `List` and
  `Contents`; `Kinds`, `Find` and `ForPlace` still see everything (a wreck's value, a part in the yard).
  `UDIShopSubsystem::KeepBookToKnown` sets it twice a second on every machine.
* `UDIManualHands::Readable` hides an undiscovered kind's book on the shelf.
* The fault board reads only trucks in front of you (a bay, or the clipboard in the field), and those are
  discovered by being there, so it needs no gate of its own.

## Co-op

Discovery is the team's: it lives in the host's contract book, is saved with it, and reaches every guest
in `SurveyedKinds`. Each machine hides its own copy of the book from that.

## Tests

* SimTest `shop_test` "The book shows only what you have discovered": the Scout alone, no hidden part
  listed or looked up, a surveyed Ranger's chapter in order, nothing hidden is the whole book.
* SimTest `economy_test`: every level has `booksNeedDiscovery`.
* `-DIContractTest` (host and guest, Tools/contract_test.ps1): `contract:discovery-start`,
  `contract:discovery-survey`, `contract:guest-discovery`.
* `-DIDirectorTest`: `director:survey-discovers` (a real wreck surveyed discovers its kind).
* Other hands-off test runs see every kind (`UDIContractSubsystem::EveryKindKnownForTests`).

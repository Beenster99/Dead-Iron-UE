# Closing the game loop

The person's plan (Claude Doc "Dead Iron UE: closing the game loop plan", approved and started 9 Dec 2026):
bend the line "a call comes in, you find the wreck, assess it, move it, restore or sell it" into a circle, so
what you restore helps you find, reach and pay for the next wreck. Stages: L0 groundwork, L1 restored trucks
earn their keep, L2 commissions, L3 restore or break, L4 provenance, L5 weather windows. The estate changing
through your work is on the subs bench (not built).

The person's answers (9 Dec): standing work yes; scarce big parts: common trucks mostly available, rare ones
often not; modern kit lowers a collector's price; commissions sometimes delivered to the customer and sometimes
collected at the yard (the customer brings a vehicle and trailer, and the team loads the truck on and straps it
down); nothing else dropped.

Numbers: `Data/Loop/loop.json`. Plain rules: `Source/DeadIron/Sim/Loop`, checked by `SimTest/Loop`. Game side:
`Source/DeadIron/Loop`. Hands-off check: `Tools/loop_test.ps1` (`-DILoopTest=host|guest`).

## L0: groundwork

Invisible to the player for now: the later stages read it.

### A truck's history (`Sim/Loop/History.h`)

Every truck the team owns remembers:

- **Where it came from** (`EOrigin`): `start` (the truck a new game starts with, or a level's start truck),
  `bought` (ordered off the shed's board, with the condition it came in: new, rough, nonrunner, wreck), or
  `wreck` (a rumoured wreck the team moved more than 40 m from where it lay: Docs/Wreck.md). It is set once and
  never changes. Its teardown age then, and the hour of play.
- **Who worked on it**: every player who took a part off or put one on, by name, once each.
- **What is in each place** (`EFate`), for the places that are not as it came: `reused` (its own part, taken
  off and put back), `renewed` (a new or reconditioned part from the parts book), `salvaged` (a part off
  another truck, which truck, and whether that part was a wreck's). A place blasted, primed, painted or worked
  on (on the truck or off it) is marked worked. A place with nothing in it counts as missing.
- **How far restored** (`Counts::Restored`): the share of its counted places (a part of its own the survey
  counts: at least 5 kg, not an upgrade, not for show) that the team's hand is in. A truck recovered as a wreck
  is **the yard's own restoration** from `restoredShare` (0.3). L1's bonus and the despatcher's "that Colossus
  you dragged out of the bog" read this.

A rumoured wreck kept for good now becomes the team's own truck (`DIOwned`): saved with the yard, and sellable
from the F2 sheet like any other (as a wreck it sells for a wreck's price: Docs/Shop.md "Selling a truck").

### What a truck can do (`Sim/Loop/Capability.h`)

One list, worked out from the truck and its fitted kit as it stands, from the same tuning the game drives it
with (`UDIVehicleUpgradeSubsystem::TuningFor`: its kind's tuning, the engine in its bay, its working upgrades'
edits): front winch (kg of pull, m of line; none while its winch part is off), second winch, crane (the most
it lifts close in with its legs down, and its reach; an upgrade's or the Drover's own), deck, underlift, tow
rating, payload, wading depth (its intake or its snorkel's head while that is on, less 0.15 m), snow (0 road
tyres, 1 its own, 2 mud tyres, 3 chains or tracks), tracks, blade, spade. A worn upgrade past half its effect
doesn't count. What no tuning says (payloads, a tow rating where the tuning has none, springs' extra payload,
tyres in snow) is in `loop.json` "capability".

A job asks for it with needs (`Need`: `crane:2000`, `tow:8000`, `winch`, `tracks`...), and a card says what is
missing in plain words ("needs a crane (2 t), needs 8 t towing"). L1 puts needs on job types.

### Parts with an identity (`PartTag`)

Every part off a truck (`ADILoosePart::Tag`) carries its kind and place, the truck it came off (its first
truck, for a part salvaged before), what it was on that truck, whether it was a wreck's own part, whether it
was bought new, and whether the team has worked on it. Parts from the parts book come tagged new
(reconditioned ones too); used ones as off some truck. A part with no tag (from before L0) goes on as salvaged.

### In the game (`Source/DeadIron/Loop`)

- `UDITruckLoop` on every truck (the host adds it as each arrives; it replicates): its history and its list,
  each sent as its text, so a friend reads the same as the host.
- `UDILoopSubsystem`: origins (the shed's order board and the director call `HostBecame`; any other owned
  truck with none yet is the start's, or a wreck if its teardown is a wreck's age), parts off and on
  (`UDITeardownComponent` calls `HostPartOff` / `HostPartOn`), the list worked out again whenever a truck's
  upgrades, places gone or engine change, and the save section `loop` (each owned truck's history by its
  actor name, put back once the trucks section has stood the trucks again).

### Checks

- `SimTest/Loop`: origins set once; a wreck's part comes off tagged as one; own part back is reused, a new one
  renewed, a used one salvaged (and from which truck, and whether off a wreck); a salvaged part off again keeps
  its first truck; worked marks; counts, the restored share and the yard's own restoration; every field of a
  history and a tag saved and read back; the list as kit goes on and off (winch off, snorkel, cranes, a worn
  crane, chains, road tyres, springs, rear winch, the Carrier's deck, the Thane's tracks, an underlift); needs,
  their words, and the list over the network.
- `SimTest/Loop/window_test` (L5): where windows come from; the same wreck open in a dry spell and shut by hours
  of heavy rain; snow up the hill; kit that widens a window; the difficulty; a bog frozen by a winter cold snap,
  firmer ground, and the thaw; the outlook against the weather that then comes (nine in ten within a game hour);
  the card's words; a waiting wreck's capped ageing.
- `-DILoopTest=host|guest` (`Tools/loop_test.ps1`): see `Source/DeadIron/Loop/DILoopTest.h` (L5: the "window"
  steps and the guest's "seewindow").

## L5: weather windows

The season decides when a wreck is easy, hard or out of reach, from the weather the estate already runs (never a
timer). Rules: `Sim/Loop/Window.h`; numbers: `Data/Loop/loop.json` `window`; game side: `Loop/UDIWindowSubsystem`.

- **A wreck's window** (`PlaceOf`): by the water (a ford, or a flooded lie) it shuts while the burns' spate is up
  (`floodShut`); on high ground (`highFrom` m or more) it is cut off by lying snow (`snowShut` m); in a bog (a soft
  spot, or buried) it shuts when the ground is waterlogged (`bogShut`) and is **best** in a hard frost. Others have
  no window. Hard going comes before shut. The weather setting's difficulty moves every threshold (`difficulty`).
- **Frost in the ground** (new, `Sim/Weather/Snow.h`): `FWeatherState::Frost` at the snow's five heights goes in
  with the air under 0 C (slower under lying snow) and comes out with warm air and rain; saved and sent with the
  weather. The ground itself firms: `FEstateGround::Softness` times `FGroundSnow::FrostFirm` (down to 0.15 frozen
  hard), so a frozen bog really carries a truck.
- **Better kit widens it** (stage L0's lists, `Fleet` over the team's owned trucks): a truck wading `wadeKit` m gets
  through a burn that is up (until `floodShutKit`), one good in snow (`snowKit`) or on tracks gets up the hill
  (until `snowShutKit`), a winch with `lineKit` m of line reaches into a wet bog (until `bogShutKit`).
- **The outlook** (`OutlookOf`) steps a copy of the weather ahead (its spells are dealt from the seed in its
  state, so it comes true) up to `ahead` game hours, for when it next shuts, opens or freezes.
- **Where the player sees it**: the job card's brief ends "Getting in: Shut: the burn is up over it. Likely open
  again about 06:00 tomorrow." (rewritten as it changes, `Book::Rebrief`); the caller says it on the CB
  (`window.lines`); the despatcher's sheet has "getting in" and answers weather questions with it; the shed radio
  reads the open wreck jobs' outlooks after the forecast.
- **Forgiving**: an offer whose window is shut is held on the board while it waits (`Book::Hold`); windows always
  open again; nothing is lost.
- **Waiting ages a wreck** (`Weathering`): each game hour of wet ground adds `rustWet` rust, each under water
  `rustUnder` rust and `grimeUnder` silt (low parts a little more), capped at `rustCap` / `grimeCap`, put on its
  parts' finishes as it goes, so the survey shows it. Saved per deal (section "windows"); a wreck stood afresh
  from a save gets its whole wait again.

## L2: commissions

Customers ask for a truck of a kind done to a brief. Rules in `Sim/Loop/Commission.h` (plain C++, `SimTest/Commission`),
numbers in `Data/Loop/commissions.json`, the game side in `Source/DeadIron/Loop/DICommission*`.

### The rules (`Sim/Loop/Commission.h`)

- **Customers**: working (list price, late floor 75%), collector (135%, floor 80%, longer clock), trade (80%,
  floor 60%, short clock). Each has fictional names, reasons, must-haves (always "yours": not a dealer's truck
  and the team's hand in at least `yoursLeast` of it), a pick of further must-haves and extras.
- **Brief items**: yours, runs, drives, brakes, can (a capability from L0, e.g. a working winch), colour, sound
  (body score), complete, body, restored, original, clean. `Check` scores a `TruckLook` line by line and says
  why a line fails in the customer's words; `Shortfall` joins the failures for the customer to say; `Sheet`
  writes the tick list.
- **Price**: base (list price x share, at the game's Economy level as the card is posted) plus `extraShare`
  per extra met. The card is repriced to it at handover (`Book::Reprice`).
- **Never lost**: `Offer::bNeverLost` and `Offer::LateFloor` (Contracts.h): past its clock a commission pays less
  a little at a time down to the customer's floor, and stays there.
- **Handover**: delivered to a place from the director's pool, or collected at the yard (`collect` per kind and
  `rigs`: the customer's Scout with a car transporter trailer, or their own Lomond Carrier).
- **Tiers**: per kind, a collector one higher; dealt only once the team's reputation has opened the tier.
- **Leads**: a taken commission for a kind the team has no truck of tells the director (`Director::SetLeads`):
  wreck calls lean to that kind (`leads.chance`, wreck types weighted x`leads.weight`).
- **Drive-off**: `PathOut` walks the way nearest the yard out; `Follow` steers along it.

### In the game (`Source/DeadIron/Loop`)

- `UDICommissionSubsystem` (host): deals from the game's seed every `deal.every` seconds (none while a test
  runs), posts board cards (goal `custom:commission`), keeps the job sheet on the best truck, looks a truck over
  at the customer's place (stopped, someone within 30 m), the collection (rings the customer, stands their rig
  by the yard after `ComeAfter`, waits for it loaded and strapped, pays, drives it off, then removes it), leads,
  and save section `commission`. A rig in the yard at a save comes again a minute after the load.
- `UDICommissionSheet` (replicated, on the truck): the sheet drawn on the dash before the passenger's seat.
- `UDICommissionHands` (every player): the hand-over prompt and click, and what the customer says.
- The car transporter trailer wires `StandHitched` and `Lashed`; until then no commission is dealt to be
  collected on a car trailer (Scouts and Wayfarers are delivered; the Ranger's Carrier rig works today).

### Checks

- `SimTest/Commission`: the data, dealing (every customer, both handovers, tiers), every brief item met and
  failed, price with extras, late pay down to the floor and never lost, a commission pays more than selling
  the same truck at every Economy level (and trade beats a rough runner's cost), save round trip, leads, the
  way out and following it.
- `-DICommissionTest=host|guest` (`Tools/commission_test.ps1`): see `Source/DeadIron/Loop/DICommissionTest.h`.

### Left for later

- The customer's place is a spot on the estate: no house, yard or person stands there yet.
- The customer's rig appears by the yard rather than driving in along the track.
- Customers speak through the prompt band, not a voice (the AI despatcher is on hold).

## Not done yet

- L3 (scarce parts, verdict, stores, wants) is in [RestoreOrBreak.md](RestoreOrBreak.md).
- L1 and L4.
- L5: the outlook's words are plain text on the card and radio; the AI despatcher speaks them only through the
  sheet. The burns' real water height in the world (Docs/Water.md) is not read: the window reads the spate
  number that raises it.
- Loose parts lying in the yard are saved since L3 ([Restore or break](RestoreOrBreak.md)).
- A truck's history and list are not shown to the player yet (L1's sale screen and job cards will).

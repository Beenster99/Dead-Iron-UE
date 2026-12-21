# Rumoured wrecks: hard to find, and surveyed

The person's ask (7 Dec 2026): a radio job gives an area to search, as a bearing and distance from the shed
(or from the truck if the job is taken on the road); wrecks are harder to find (in a barn, under trees,
partly buried, in sections with parts missing, fire or flood damaged), each with its own extraction
challenge; and a wreck is surveyed by clicking through its parts, each graded from "do nothing" to "full
restoration", giving a low-to-high value for the whole wreck and whether to take it whole or just parts.

Player help: `Data/Help/Topics/wrecks.md`. Numbers: `Data/Wreck/wreck.json`. Plain rules: `Source/DeadIron/Sim/Wreck`
(`Wreck.h` the lies, `Survey.h` the survey), checked by `SimTest/Wreck`. Game side: `Source/DeadIron/Wreck`
(`UDIWreckSubsystem`, `UDISurveyHands`).

## Dealing

The director (Docs/Director.md) deals `rumouredWreck` over the CB (tier 2; `Data/Contracts/types.json`), with
`lies` in `Data/Director/director.json`: each lie lists the spots it fits (and for trees, the place's
setting), a weight and, for a flood, its own condition (`drowned`). The deal keeps its lie (`Deal::Lie`, saved).
Every wreck's body is `age` old (0.97) and its engine `abandoned` unless the lie says otherwise. The caller
says how it lies (`Data/Radio/lines.json` `rumouredWreck.<lie>`; vehicles are "it").

Its goals are `found` (within the lie's `foundWithin`, not the usual 35 m) and `custom:surveyed`
(`UDIWreckSubsystem::SurveyedKey`). Once its contract is over the wreck stays: moved more than 40 m from where it
lay, it is the team's for good (the director forgets it); left there, it goes an hour of play after, once
nobody is within 150 m.

## The bearing and distance

`DeadIronRadio::Radio::First` and `Back` take where the wedge is from. A call-in's title is "Bearing 315
(north-west), about a mile from the yard". Taking a CB job in a cab away from the yard (`InCabAway`) calls
`Director::HeardFrom`: the caller gives it again from the cab (the card's wedge amended, the call heard
again), and call backs after are from there (`Director::FromOf`, saved).

## The lies

| Lie | Spots | Found within | What `UDIWreckSubsystem::HostApply` does |
|---|---|---|---|
| barn | track | 9 m | FredDibnah's open-fronted lean-to (`SM_context_farm_lean_to`, 18.7 x 9 m) stood over it, open front to the way (`Director` `WayOut`), the wreck in its wide bay facing out. Its walls are circles the trucks hit (an `IObstacleSource` on the estate ground) and the mesh blocks people |
| trees | track, soft (setting trees) | 20 m | Nothing more: the trees are the estate's |
| buried | soft | 30 m | Every wheel sunk 0.45 m (`WheelState::Sink`: rolling brings it back up); low parts rustier |
| sections | track, soft | 35 m | 2-4 parts put down 5-16 m round it (`ADILoosePart`), 1-3 gone (`UDITeardownComponent::HostStrip`, `Teardown::Strip`). Only body parts (`sectionParts`), never one another still hangs on, never a wheel |
| fire | track | 35 m | Every finish rust and soot, paint gone, sheet holed; glass, rubber, canvas and `burnParts` gone |
| flood | ford, soft | 30 m | Silt in every finish, low parts rustier; engine `drowned` |

## A fallen tree

Some wrecks have a tree down across them (`fallenTree` in wreck.json: chance by lie, most often one in the
trees, never one in a barn). `HostDropLog` lays the estate's bare ash (`SM_Tree_ash_0_bare`, 13.4 m) with its
root 3.5 m to one side and its trunk resting on the wreck (`DeadIronWreck::LogOver`, from the deal's seed). It
is an `ADIWreckLog` (replicated) whose hook is one of the recovery world's spare anchors
(`UDIRecoverySubsystem::SpareAnchors`, the first six anchors on every machine, parked underground until placed;
each machine places its own from the log's replicated `HookAt`), so a winch hook or a tree strap goes on it as on
any tree, 1.5 m up the trunk from the root.

While it lies across, `HostTickLogs` holds the wreck where it is (its sim position across the ground; it still
settles up and down). Each tick a winch anchored on its hook (or through a strap's block on it) drags it toward
the fairlead (or block) once the cable's tension passes `drag` (14 kN): `DeadIronWreck::Drag`, `give` m per N
over that, at most 0.5 m/s, its top trailing behind the hook. Once no part of its stout 9 m of trunk is within
1.6 m of the wreck's middle the wreck is free. The survey says so while it's on. The tree goes once its wreck
does (or once it's off a wreck the director has finished with), freeing its anchor.

Room for a chainsaw: `Log::Cut` (m from the root where the trunk is cut through; `LogGap` already reads it). No
chainsaw sets it yet.

## Surveying

With the clipboard in hand (Docs/Diagnosis.md), `UDIDiagnosisHands` first asks `UDISurveyHands::Aimed`: one of
a wreck's parts (a truck whose teardown `Age` is 0.95 or more, nobody driving it) within 3 m of the eye. Then
the prompt is "survey the bonnet" and a left click sends `ServerSurvey`; anywhere else the clipboard opens the
truck's card as before. The host (`HostSurvey`) checks the clipboard and that the surveyor is near the part,
grades it (`DeadIronSurvey::GradeOf`: rust, holes, bends, dents, grime, and the truck sim's wear and faults on
that part) and says back the part's line and the wreck's summary.

Grades: Do nothing, Clean up, Repair, Rebuild, Full restoration (`cuts` on a 0..1 score). Each is worth a band of
the part's price new in the parts book (`bands`); a part not yet surveyed counts as `unknown` (0.02 to 0.55 of
new), so the whole wreck's range narrows with each part. Only parts of 5 kg or more count. Once 35% are surveyed
it advises: strip it when its three best carryable parts (under 150 kg) are 55% of the surveyed worth, else take
it whole; the contract's `surveyed` goal is met then too. The CB's job list shows `ShortLine`. Surveys of the
director's wrecks are saved by deal (section "wreck").

## The job sheet

Motorbikes plan M6, "recce by bike". Once enough of a wreck is surveyed for the advice, the host writes its job
sheet (`Sim/Wreck/JobSheet`, numbers in `Data/Wreck/jobsheet.json`): what its recovery will need, so the crew
loads the right truck with the right kit first time. Nothing is paid for it (no recce bonus, the person, 18 Dec).

- **Carry**: the smallest deck that takes its weight and length (the same rule as `Sim/Haul/Deck` DeckWhyNot),
  from every kind's own tuning (`Data/Sim/Vehicles/<kind>.json`: mass, axles, body ends, deck, winch, trailer); a
  trailer's deck says "towed". Or tow it home on its own wheels when they turn.
- **Winch**: the pull it takes, its weight times a share along the ground (rolling 0.05, dragged 0.55 on locked,
  burnt or missing wheels, more in soft ground and for every metre sunk) plus its weight up the steepest pitch
  when it lies below the track. The lightest other truck whose winch is up to that with 30% over, or one through
  a snatch block (twice the pull).
- **Bring**: tree strap and block (down a bank, too steep, in the trees, no track near; or a ground anchor when
  nothing within 25 m to anchor to), planks (two, or two pairs to leapfrog, for 6 m or more of bog on the straight
  way in from the nearest track), a shovel (sunk), the lifting bag (on its side), the tree strap for a fallen tree
  across it, room for the pieces lying round it.
- **Way in**: how far off the track and how far below it, the steepest pitch, bog, burns, open water and rock.
- **Notes**: its lie (out of a barn's front only, burnt, flooded) and wheels off or seized.

The surveyor is told "Job sheet written" with its first line; the whole sheet is pinned under the wreck's card on
the noticeboard (`FDIContractView::JobSheet`, `SDIContractsPage`) and over the brief on the card's note on the cork
(`DIContractPinboard`). It is worked out afresh after a load. `SimTest/Wreck/job_sheet_test` checks it with the
real fleet over made-up ground (a Scout by the track, a Ranger down a bank in the trees, a buried Ranger in bog, a
burnt Drover on its side).

## Beacons and route notes

With the clipboard in hand, AltWork (the right mouse, rebindable) marks where you look, up to 60 m off, for the
whole team (`Wreck/DIBeacon`: `ADIBeacon` replicated, `UDIBeaconHands` on every character):

- Within 40 m of a wreck surveyed enough: its **beacon** (one each, "Wreck: Tarbert Ranger"). Everyone sees it on
  screen at any range (held at the screen's edge when off it) with its distance, on the paper map as a red flag
  with its name, and while the compass is in hand or held up, its bearing and distance from where you stand. It
  goes when the wreck does.
- Anywhere else: a **route note**, "Cross here". Again on your own note (within 4 m) changes it: Bog, Gate, Rocky,
  Note, then it is rubbed out. Notes show on screen within 600 m and on the map as small pencilled words; 40 each,
  the oldest goes.

They are kept in the host's save (section "beacons").

## Checks

- `SimTest/Wreck`: fallen trees (how often, across the wreck, the same from a seed, held under its drag,
  dragged off no faster than it slides, a cut trunk no longer pins); lies fit their places and all six come up, a flood is drowned, saves keep the lie and where
  the call was taken; every wedge holds the wreck from the yard or the cab and a call back narrows it; titles give
  the bearing and distance; the barn's walls clear the wreck, open to the front and shut at the back, whichever
  way it faces; sections, burning, silt and burying; grades, ranges, narrowing and the advice.
- `-DIDirectorTest=host` (`Tools/director_test.ps1`): after the chance encounter, a rumoured wreck is dealt and
  stood with its lie done (a barn has its shed, a buried one is sunk, one in sections has parts off), its card
  gives a bearing, it is surveyed part by part until its range is known (narrowing each time), and walked up to:
  the contract is done. A fallen tree is put across it (if its lie didn't): it holds the wreck, a pull under its
  drag doesn't move it, and winching drags it off, its hook going with it. Not in it yet: taking a job from a cab (the Sim checks cover the wedge from the cab).

## Not done yet

- No chainsaw: a fallen tree only comes off by winching. People walk through it (the tree mesh has no
  collision), and it can't be carried or stood back up.
- A wreck re-stood from a save is stood afresh where it lay (as every director truck is).
- The lying parts of a wreck in sections aren't surveyed (they can be carried home and sold as any loose part).

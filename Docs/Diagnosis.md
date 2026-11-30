# Diagnosis: the help's fault finding and "What's wrong with her?"

Players asked (30 Nov 2026) for two things:

1. A **Help section for vehicles** covering many problems: what each sounds like, a checklist to try,
   and how to fix it once found.
2. **"What's wrong with her?" (F1)** to give a hint specific to *this* truck, like a cheat.

## The help section

`Data/Help/sections.txt` has a section **Diagnosing faults**, after Find, fix and start:

| Topic | What |
|---|---|
| `diagnose` | The method (listen, dials, open her up, measure, one fix at a time), where to look, and the cheat page |
| `diagnose-sounds` | What she does, starting and running, against what it could be |
| `diagnose-electrics` | Flat batteries, seized starter, worn starter, damp starter |
| `diagnose-fuel` | Dry tank, air in the fuel line, water in the fuel filter, seized stop lever |
| `diagnose-engine` | Drowned, seized and worn engine, leaking radiator, oil leak, low water or oil |
| `diagnose-running-gear` | Flat, perished and missing tyre, broken wheel, brakes rusted on, slack handbrake, stripped gearbox |

Each fault there is a `## <Name>` heading with **What she does**, a **Checklist** and a **Fix**.

## The cheat page

`Source/DeadIron/Sim/Fix/Diagnosis.h/.cpp` (plain C++17) holds one `Diagnosis` per fault the truck sim
models (Faults.h `bModelled`): its player name (the heading above), the topic, the order to see to it
(what stops her turning over, then firing, then the rest), what she does, what it is, and the steps.
`HerFaultsTopic(HerLook)` writes a whole topic file, id `her-faults`, "What's wrong with her?", for one
truck now: her faults by order with the steps (a wheel's number filled in from the fault's slot), then
her water and oil if low (below `LowWater` 0.8 / `LowOil` 0.75); with nothing wrong it says so, with the
master switch and stop knob if they're why she won't go.

In the game:

- The host puts her fault ids in the replicated fix view (`FDIFixView::Faults`, from `FaultsOf`), so a
  guest's page is the same as the host's.
- `UDIFixComponent::HerLook()` / `HerTopicText()` build the page from the view.
- `ADIPlayerController::OpenHelp` finds the truck you're in, or the nearest within 8 m on foot. If she has
  anything wrong (`HasTrouble`), F1 opens at that page; the page is in the contents (Diagnosing faults)
  whenever there's a truck near, even if she is fine.
- `FDIHelpLibrary::With(Text)` reads the topics again with the page added, so its links and search work.
- The cab's "she turns over but won't fire" hint now names the page.

## Tests

`SimTest/Fix/diagnosis_test.cpp`: every modelled fault has a diagnosis; each one's topic file exists
and has its `## <Name>` heading; the page parses with the game's help parser for every fault alone, all
at once, low fluids and a healthy truck, and links only to topics that exist; faults come in order; a
dealt truck's real faults (each condition, from `DealCondition`) are all on its page.

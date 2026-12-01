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

## The fault-finding board

Asked for by the person on 30 Nov 2026 (plan: "Dead Iron UE: fault-finding board plan"). One whiteboard on
the shed wall, a bay drop-down at its top (1 to 4), and a job card for the vehicle standing in that bay.
The card asks what she does (a symptom), then one question at a time, each usually a test done on the
truck; the suspects narrow until one is left and confirmed. It only knows what players found out: it
never reads her faults. The cheat page above stays the cheat.

### The charts (stage D0)

`Data/Diagnosis/*.json`, one file per area, merged (ids are unique across files, compared
case-insensitively): `core.json` (the board's: every symptom a card starts from, the shared checks and
the 22 faults the game had before the board), `leaks.json` (the oil leaks), `engine.json`, `running.json`
and `machines.json` (the fault threads'). Each has `symptoms`, `checks` and `suspects`:

| | Fields |
|---|---|
| symptom | `id` (kebab-case), `title` (the player's words), `say`, `order` (core 10-90, engine 100-199, leaks 200-249, running gear 300-399, machines 500-599), `needs` |
| check | `id`, `ask` (what to do), `why` (the "why we ask" line), `tool` (a kit item id or ""), `where` (the slot or place the board points at), `order`, `needs`, `answers` (2-6: `id`, `say`, exactly one `ok`: a sound truck's) |
| suspect | `fault` (Sim/Fix's id), `symptoms`, `part` (what the part does), `needs`, `expect`, `comesAndGoes` |

`expect` maps a check to every answer the fault can give there; a check left out means the fault gives
the sound truck's answer, and `["*"]` means "can't tell". **needs** words: `engine`, `trailer`, `diesel`,
`petrol`, `wheels`, `tracks`, `slot:<id>`, `kind:<id>`, `upgrade:<id>` (or `upgrade:<a>|<b>|<c>`: any one of them fitted) (all must hold). A suspect also needs
`FaultApplies` (her kind has its slot).

**A card** (`Sim/Diagnosis/Chart.h`, plain C++, shared by the board and the tests): the symptom, the answers
(who gave each, typed or by a test), the checks skipped ("can't do this now") and the faults put right.
`Evaluate` says which suspects are in and out (and which answer ruled each out), the next question and
every useful one (the whole-chart view):

- An answer rules out every suspect that can't give it. Answers can be changed or taken back at any time.
- Guided: the next question is the applicable, unanswered check that splits the suspects still in, scored by
  the most any likely answer leaves in, then the total, then the chart's order.
- One suspect left is **found** once an answer it gives and a sound truck wouldn't has been seen; until then
  the card asks the check that would show it. All ruled out: **nothing on this chart**.
- Put right and she still does it: `FixedAndAgain` clears the answers, keeps that suspect out and starts
  again (several faults at once).

**Observers** (`Sim/Diagnosis/Observe.h`): each check has one, which does the test on a bench copy of the
truck (`Bench`: her kind, state and fixing, crank and run helpers) and says the answer. An observer reads
only what the test shows (the meter's volts, the bowl, whether the engine turns by hand), never her fault
list. Each area keeps its own in `Observe<Area>.cpp`. The small classifiers (`VoltsAnswer`, `BowlAnswer`...)
are what the game calls when a player really does the test (stage D2).

**The solver** (`SimTest/Diagnosis/solver_test`, CI): the charts load and keep their rules; every check has
an observer; every modelled fault has a suspect; for every vehicle kind (trailers too), every fault she can
have and every symptom it shows under, a truck as the game finds one (stood, then that fault dealt) is
worked in guided mode with every answer from the observers, and must end found at that fault. A sound truck
must end "nothing" on every card. It prints how many questions the cards took (D0: 245 cards, at most 6,
2.5 on average).

**Help from the charts:** `python3 Tools/diagnosis/make_help.py` writes `Data/Help/Topics/board-charts.md`
(every chart whole, one section per symptom: suspects, what each part does, every question with its "why
we ask" and what each answer leaves in; one page, so it never outranks the hand-written topics in search). The Help CI runs it with `--check`, so the board and help can't disagree.
Suspects' names are their Fix/Diagnosis rows' (`Name`), which keep their `## ` headings (diagnosis_test).

### The board in the shed (stage D1)

**The models** (Blender scripts, committed with their .glb; no engine shapes): the whiteboard,
`Tools/diagnosis/blender_board.py` → `Data/Diagnosis/Models/fault_board.glb` (1.5 x 1.0 m white enamel in a
brushed aluminium frame, grey corner caps, a navy header strip, a pen tray with three markers and an eraser,
two wall brackets, and a steel hook on the wall at its right). It is a shed prop (`fault_board`, set
`diagnosis` in `Tools/shed/make_layout.py`), placed on the yard shed's west wall in `Data/Shed/layout.json`
(tag `DIDiagnosisBoard`; the estate inherits the yard's shed) and imported by `Tools/shed/ue_shed.py`. The
clipboard is a kit thing, `clipboard` in `Data/Kit/items.json` (equipment, small, actor
`Diagnosis/DIClipboard`), modelled with the hand tools (`Tools/tools/blender_hand_tools.py build_clipboard`:
hardboard, a printed job card, spring clip, pencil and a moulded carry handle it's held and hung by; its
hold in `HOLDS`, its view in `Sim/Avatar/ToolGrip`, checked by grip_test).

**The board's state** (`Sim/Diagnosis/Board.h`, plain C++, `SimTest/Diagnosis/board_test`): the bay the
drop-down points at (1-4; bay 3 is the truck bay over the pit, 1 and 2 west of it, 4 east), guided or whole
chart, a card for every truck that has had one (kept under her name, so it follows her between bays and onto
the clipboard), and the casebook (the last 200 faults put right: kind, symptom, fault, who worked it, how
many answers and how many of them by tests). It changes only by one-line commands (`bay`, `mode`,
`symptom`, `answer`, `clear`, `skip`, `fixed`, `drop`), checked against the charts; `Save`/`Load` carry the
whole board as text.

**In the game** (`Source/DeadIron/Diagnosis`):

- `UDIDiagnosisSubsystem` reads the charts from `Data/Diagnosis` (staged as files), holds the board on the
  host, applies players' commands (`HostApply`, writing who answered and when) and tests' answers
  (`HostTestAnswer`, D2), saves it (section `diagnosis`) and sends it as text in `ADIDiagnosisState` (with the
  host's name for each truck, since a guest's copy has its own). It finds the truck in a bay from the
  `DITruckBay` actor (bays 3 m wide side by side), and hangs the clipboard on the hook at the start.
- `ADIDiagnosisBoardView` writes on the whiteboard, on every machine: FAULT FINDING and `[ BAY n v ]` on the
  header, then the bay's truck and what she does, the question being asked or what was found, the answers
  so far with who gave them, and what is still suspected.
- `UDIDiagnosisHands` (every character): looking at the board within 2.6 m, Interact (left mouse or E, pad A)
  opens `SDIDiagnosisPanel`; with the clipboard in hand within 6 m of a truck (away from the board) it opens
  her card instead (the press doesn't also put the clipboard down). The host takes a command only from a
  player within 6 m of the board, or, for a card, from one holding the clipboard by that truck; the drop-down
  and the view mode are the board's alone.
- `SDIDiagnosisPanel`: the header (the bay drop-down, one question at a time or the whole chart, the
  casebook), then the card: pick what she does; the question with why we ask it and where, a button per
  answer and "can't do this now"; found, with "fixed it: try her again"; nothing on this chart; several the
  tests can't tell apart. Under it the answers so far (each can be taken back) and what's in and out.
- `ADIClipboard`: put down within 70 cm of the hook, it hangs itself back on it.

**The check:** `Tools/diagnosis/diagnosis_test.ps1` (two copies, `-DIDiagnosisTest=host|guest`,
`Diagnosis/DIDiagnosisTest.h`): the two work a flat-battery card on the Ranger in bay 3, a question each in
turn, both see it found, then the casebook, the save, the clipboard's card by the truck and the clipboard
back on its hook.

### Tests fill themselves in (stage D2)

A test a player really does on a truck writes its own answer on her card, read from her state as it is at
that moment with the same observers and classifiers the solver uses (`Sim/Diagnosis/Recorder.h`, plain C++),
so the board and its proof can't disagree. Never her fault list. The answer carries who did it and is marked
as written by a test; a hand-typed answer can still change it, and the same test again only writes when it
reads differently.

| Test on her | Writes | How |
| --- | --- | --- |
| The multimeter's probes on her terminals (locker open) a moment, not cranking | `volts-rest` | `UDIDiagnosisHands` watches the fix hands' aim; after 1 s it tells the host (`ServerLooked`), which checks the player is by her with the tool and calls `HostLookedAt` |
| A look at the glass bowl (drain tap), hands empty, bonnet up | `bowl` | same |
| A hand on her starter (or the dispersant at it), bonnet up | `starter-damp` | same |
| A look in her tank with the filler cap off | `tank` | same |
| The foot pump's gauge on every one of her tyres in turn | `tyres-look` (the worst) | same, once every wheel has had it |
| A stroke of the primer with the bleed screw open | `bleed` | `UDIFixHands::ServerPrime` → `HostBled` |
| A crank of a good few seconds (or till she fires), then 3 s to settle | `crank`, `smoke-crank`; `volts-crank` if a meter was on her terminals all the while | `CrankWatch` per truck in the subsystem's tick, fed her starter; a tap of the key (under 4 s, not fired) says nothing |
| Her spark plugs out in the hand (Workshop) | `plug-look`: "fouled" at the first fouled one, "clean" once every one has been out clean | `UDIWorkshopHands::ServerTakeOff` → `HostPartOut` (`PlugWatch`) |
| A burnt-out glow plug out in the hand | `glow-test` "dead" | same |

Under each question the panel says what to do on her for it to write itself in (`TestOnHer`). The rest
(the bar on the pulley, compression, a drive...) are answered by hand.

**The proof:** `SimTest/Diagnosis/recorder_test` works every chart card on every kind doing the tests the
board asks for: every answer a test writes agrees with the solver's observer, every card is still found, and
117 of 245 cards are solved with no typed answer at all (the Ranger's flat batteries among them). In the game
the host's half of `diagnosis_test.ps1` flattens the Ranger's batteries, begins a new card, and the meter on
her terminals, a hand on her starter and one crank find the flat batteries with nothing typed
(`diag:tests-wrote`, `diag:found-by-tests`).

### Learning and depth (stage D6)

- **Why we ask:** every check carries `why` in the charts; the panel shows it under each question, in
  guided and whole-chart mode alike (D1), with where, the tool and how the test writes itself in (D2).
- **The casebook** (D1): every fault put right with "Fixed it", newest first, from the panel's header.
- **Guided or whole chart** (D1): `mode` on the board; guided is the default.
- **Several faults at once:** "Fixed it: try her again" clears the answers and strikes that suspect off
  (`Card::FixedAndAgain`), so the card goes on with what is left. When no suspect fits every answer,
  `Evaluate` names the **likeliest** (`CardView::Likely`: the suspect that explains most of what was found
  wrong, fewest answers against it) and the panel offers "Fixed it: try her again" for it; the whiteboard
  writes MORE THAN ONE FAULT? Proof: `SimTest/Diagnosis/several_test` deals three faults at once on the Ranger
  (three sets: batteries, tank and stop; damp starter, water in the filter and tank; batteries, filter and
  stop), answers every question from what she shows, and puts right each fault the card names: every one is
  real, all three are cleared one a round, and then she starts.
- **Faults that come and go:** a suspect with `comesAndGoes` lists the check's ok answer among those it can
  give, so a sound reading never clears it; `ShowsAt` counts a check where it can read otherwise, so the
  board still asks there, and while one is in (`CardView::bComesAndGoes`) the panel says to do the test again
  when she's playing up. (several_test checks a chart of its own with one.)
- **Diagnosis-only contracts:** `diagnose` in `Data/Contracts/types.json` ("Find what's wrong", tier 2,
  £160) dealt by the director (`Data/Director/director.json`: on the track, from the board or the CB, the
  fix-on-site conditions plus flat batteries and a dry tank) with the goal `custom:diagnosed`, which
  `UDIDiagnosisSubsystem::HostDiagnosed` answers: her card has found a fault and it's one she really has.
  That is the contract's own check on the host; the board never reads her faults, and there is no bonus for
  a right diagnosis on any other job (the person's decision). Callers' words in `Data/Radio/lines.json`.
- **Help pictures:** `board-wall` and `board-clipboard` in `Data/Help/shots.json`, taken by
  `Tools/help/help_shots.ps1` in the stage-end PC run.

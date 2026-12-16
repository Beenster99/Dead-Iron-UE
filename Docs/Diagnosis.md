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
| check | `id`, `ask` (what to do), `short` (the chart's few words, at most 26 letters: "Volts at rest?"), `why` (the "why we ask" line), `tool` (a kit item id or ""), `where` (the slot or place the board points at), `order`, `needs`, `answers` (2-6: `id`, `say`, exactly one `ok`: a sound truck's; an optional `short` for the arrow, else `say` up to its first colon, comma or bracket, at most 22 letters) |
| suspect | `fault` (Sim/Fix's id), `symptoms`, `part` (what the part does), `needs`, `expect`, `comesAndGoes` |

`expect` maps a check to every answer the fault can give there; a check left out means the fault gives
the sound truck's answer, and `["*"]` means "can't tell". **needs** words: `engine`, `trailer`, `diesel`,
`petrol`, `wheels`, `tracks`, `airbrakes` (V3 M7b: her brakes plumbed for air), `slot:<id>`, `kind:<id>`, `upgrade:<id>` (or `upgrade:<a>|<b>|<c>`: any one of them fitted) (all must hold). A suspect also needs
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
`Tools/diagnosis/blender_board.py` → `Data/Diagnosis/Models/fault_board.glb` (2.4 x 1.5 m white enamel in a
brushed aluminium frame, grey corner caps, a pen tray with three markers and an eraser, three wall brackets,
and a steel hook on the wall at its right, 39 cm above its foot). It is a shed prop (`fault_board`, set
`diagnosis` in `Tools/shed/make_layout.py`), placed on the yard shed's back wall behind bay 2 (the person,
1 Dec 2026: "bigger and on the wall behind Bay 2"; its foot 1.15 m up, over the drums; the pressure washer moved
along to bay 1's end of the wall) in `Data/Shed/layout.json`, clear of the frame's steel column at x 450 (0.8.0
had it behind the column; the person: "placed behind a steel column - please make it all look neater"): it
spans about x 474-730, its hook 2 cm clear of the column. `make_layout.py --check` now fails any shed prop that
stands in one of the frame's steel columns (`FRAME_COLUMNS`, `check_columns`; it found the fuel tank upgrade in
one too, moved 15 cm off the front wall). 0.8.0 also showed the old 1.5 m board behind the new chart: ue_shed.py
re-imported a changed model only for the washer and shed sets, so the board kept its old mesh; every set of our
own models is now re-imported whenever its file changes
(tag `DIDiagnosisBoard`; the estate inherits the yard's shed) and imported by `Tools/shed/ue_shed.py`. The
clipboard is a kit thing, `clipboard` in `Data/Kit/items.json` (equipment, small, actor
`Diagnosis/DIClipboard`), modelled with the hand tools (`Tools/tools/blender_hand_tools.py build_clipboard`:
hardboard, a printed job card, spring clip, pencil and a moulded carry handle it's held and hung by; its
hold in `HOLDS`, its view in `Sim/Avatar/ToolGrip`, checked by grip_test).

**The board's state** (`Sim/Diagnosis/Board.h`, plain C++, `SimTest/Diagnosis/board_test`): the bay the
drop-down points at (1-4 left to right as you walk in; bay 2 is the truck bay over the pit, 1 east of it, 3 and 4 west), guided or whole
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
- `ADIDiagnosisBoardView` draws on the whiteboard, on every machine: the card of the truck in the bay as a
  flow chart ("The flow chart on the board" below).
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
`Diagnosis/DIDiagnosisTest.h`): the two work a flat-battery card on the Ranger in bay 2, a question each in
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

### The flow chart on the board

Asked for by the person on 1 Dec 2026: "show a flow diagram for the fault resolution, not just a list of
questions. once we have worked through the questions and we have diagnosed the problem it would be great if
it pointed to the right page in the Haynes manual to help us to fix it. It could also tell us what to do on
the board. Take some of the graphics styling from the Haynes manual".

**The layout** (`Sim/Diagnosis/Flow.h`, plain C++, `SimTest/Diagnosis/flow_test`): `BuildFlow` lays a card
out on a grid. Down the middle: what she does (with how many suspects), then each question answered in a
pointed box, a flow chart's decision (its `short` words, who answered or "tested by"), the answer given written on the arrow down (the
answer's short words), and what that answer ruled out in a grey note to its right. More than six answers
fold the earliest into one box ("4 earlier answers"), so a card never runs past 12 rows. Then where the
card is now:

- **asking:** the question to answer now, lit, with where on her it's done ("at her fuel filter"), and an
  arrow for each answer to what it would leave: "Found: ...", "2 left: ...", "Only one left" or "Nothing fits";
- **found** (or **likeliest first**, when no one fault fits): the fault boxed and lit, a cloth-green tab
  beside it with her workshop manual's page (`ManualFor` reads `Data/Manuals/<kind>/pages.json` "faults",
  the page's own heading from its "heads"; Docs/Manuals.md), and four numbered steps under it
  (`FixSteps`): turn to the page (or look it up in her manual) on the shelf on the west wall, put the part
  right, press Fixed it on the board, try her again;
- **stuck** (nothing fits, or tests that can't part the last few): a red box saying so.

flow_test lays out every stage of a flat-battery card answered as the truck shows, a long card, and every
symptom walked by its worst answers and by its first (one box to a cell, every arrow between boxes, exactly one
lit), and checks every check's `short` fits.

**The words fitted to the boxes** (`Sim/Diagnosis/FlowFace.h`, plain C++; the person of 0.8.0: "the problem
solving board is messy, please adjust the font to fit the flow diagram. make sure that text is wrapped
properly"): `PlaceFlow` places the boxes on the face (the board's 1880 x 1150 with its header, or the panel's
rows), and `FitAll` fits each box's words to it: wrapped at spaces (a word too long for the box broken with a
hyphen), each line's true height allowed for (0.8.0 spaced lines at 1.45 x the point size, under a real line's
height, so they overlapped), and the size brought down a point at a time, to no less than 9 points, until they
fit; a question's words inside its pointed ends (0.8.0's diamond held too few). Boxes of a kind (the
questions, the notes, the steps, a row's outcomes) share one size, the most crowded one's, and the answers on
the arrows share one size, sat on the arrow between where it turns down and its head. Only the panel's chart,
its columns narrower, may leave out the words under a title (who answered, what a suspect is), which the panel
says in full under it; never the manual's page. flow_test checks every chart it lays out fits, on the board and
in the panel, with a measure that errs wide (`FlowMeasureWide`), and that words too long are caught; the game
measures with Slate's own font measure. `FLOW_DUMP=dir` writes each picture's boxes and fitted lines too.

**The drawing** (`Diagnosis/SDIFlowChart`, Slate, `UDIDiagnosisSubsystem::SheetOf`): in the manuals' look
("The look" in Docs/Manuals.md): a cloth-green header bar with FAULT FINDING in foil and the bay tab, an
orange rule under it, condensed capitals for headings, ink on paper, and one spot orange for where the team
is (the lit box, with a NOW tag) and the step numbers; green for a fault an answer would find, amber for
some left, red for nothing fits; a key along the foot, brought down to fit across, as is the truck's line. On the whiteboard it is a world-space widget
component on the face (1880 x 1150 pixels, 2.32 x 1.42 m, 1.5 mm proud of the enamel), redrawn only when
the board's card changes (a manual redraw), so it costs nothing a frame. The panel up close shows the same
chart over the question's buttons, and, once a fault is named, the page and the numbered steps.
`Written()` gives every word drawn, which diagnosis_test reads.

Up close, the panel's "Open her manual at page N" button closes the panel and opens her book at that page
(`UDIManualHands::OpenAt`, Docs/Manuals.md).

The panel's buttons are solid, so they read as buttons (0.8.0's plain ones looked greyed out; the person: "The
buttons look greyed out, they should stand out a bit more"): an answer or choice in cloth green with paper
lettering, the step that moves the job on (Fixed it, open the manual, the bay it points at) in the spot orange
with white, the header's in foil, and the minor ones (take back, can't do this now, new card, close) outlined
in ink on paper; each a shade lighter under the pointer (`PanelStyle` in `Diagnosis/SDIDiagnosisPanel.cpp`).

### Learning and depth (stage D6)

- **Why we ask:** every check carries `why` in the charts; the panel shows it under each question, in
  guided and whole-chart mode alike (D1), with where, the tool and how the test writes itself in (D2).
- **The casebook** (D1): every fault put right with "Fixed it", newest first, from the panel's header.
- **Guided or whole chart** (D1): `mode` on the board; guided is the default.
- **Several faults at once:** "Fixed it: try her again" clears the answers and strikes that suspect off
  (`Card::FixedAndAgain`), so the card goes on with what is left. When no suspect fits every answer,
  `Evaluate` names the **likeliest** (`CardView::Likely`: the suspect that explains most of what was found
  wrong, fewest answers against it) and the panel offers "Fixed it: try her again" for it; the whiteboard's
  chart boxes it as LIKELIEST FIRST, with its page and steps. Proof: `SimTest/Diagnosis/several_test` deals three faults at once on the Ranger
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

## Special machines (D5)

The tank's tracks, the winches and their power take-off, cranes and their legs, trailers, and the kit
fitted as upgrades: 17 faults (14 new; the Thane's thrown and parted track and seized road wheel, Dead
Iron's own, now have hands). Plain C++ rules in `Sim/Fix/MachineRules.h` (header only), the faults in
`Sim/Fix/MachineFaults.inl` (part of `Faults()`), the rows in `Sim/Fix/MachineDiagnosis.inl`, the chart
`Data/Diagnosis/machines.json` (orders 500-599), its observers `Sim/Diagnosis/ObserveMachines.cpp`, the
help topic `diagnose-machines` ("Special machines: tracks, cranes, trailers").

| Fault | Part (slot) | What she does | Clue | Mended with |
|---|---|---|---|---|
| thrownTrack | trackL/R | that side drives nothing | the track lies off its sprocket, whole | tensioner slackened (torque wrench), walked on in first, taken up |
| brokenTrack | trackL/R | the same | parted at a link | **track link and pin**, then as above |
| seizedRoadWheel | trackL/R | pulls to one side, labours | that side's hubs hot after a run | oil can on the hubs, drive to and fro: it wears free |
| slackTrack | tensionerL/R | the track keeps coming off on hard turns | sags a hand's breadth; grease weeps when taken up | **track tensioner** |
| wornSprocket | sprocketL/R | a clack every 2.2 s pulling hard; a slack track comes off it twice as soon | hooked teeth | **sprocket ring** |
| shearedWinchPin | winch | the lever's worked, the drum doesn't turn | the PTO shaft turns, the drum doesn't | **winch shear pin** |
| wornPtoSelector | pto | nothing turns | the PTO shaft stands still | **PTO selector fork** |
| wornWinchClutch | winch | the drum squeals and slips early | the cable's sound | **winch safety clutch** |
| frayedWinchCable | winch | the cable stretches, pings, gives | broken strands like whiskers | **winch cable** |
| burntWinchSolenoid | (electric winch upgrade) | the control clicks, the motor never turns | batteries good on the meter | **winch solenoid pack** |
| leakingCraneRam | the crane upgrade's place | the boom creeps down under a load | ram rod wet with oil | **crane ram seal kit** |
| wornCranePump | the crane's place | whines, stalls at half its rating | ram dry | **crane hydraulic pump** |
| stuckLegValve | the legs upgrade's place | legs stay up, the crane lifts its no-legs share | legs don't move off the remote | **leg control valve** |
| wornTowEye | coupling (trailers) | a clunk at every pull away and stop | the drawbar rocks on its pin | **towing eye** |
| corrodedTrailerPlug | trailerPlug (trailers) | trailer lamps dark, the tug's lit | green pins | **seven-pin trailer plug** |
| leakingAirLine | upg_compressor | hiss; horns weak, tyre kit won't pump | hiss at the palm coupling | **air line palm coupling** |
| blownKitFuse | a lamp kit's place | added lamps dark | fuse holder's glass blackened | **in-line fuse holder** |

**Where they live.** Each fault is a condition on its part (`TruckState::SetFault` by slot). The new slots
are in `Data/Sim/Vehicles/<kind>.json`: `winch` and `pto` on every truck with a front winch,
`tensionerL/R` and `sprocketL/R` on the Thane, `coupling` and `trailerPlug` on the Sixty and the box
trailer. Upgrade faults sit on the upgrade's own place (`upg_<id>`) so they come off with it; their chart
suspects need `upgrade:<a>|<b>|...`. A crane's ram and pump, the legs' valve and the lamp kits' fuse are
one system: the one spare mends it.

**Sim.** The winch (`Sim/Recovery`): a sheared pin or worn selector leaves the front drum still; a burnt
solenoid stops an electric one; a worn clutch or frayed cable lowers what it holds (`WinchHold`). The
tracks (`Sim/Vehicle/Truck.cpp` StepTracks): a worn sprocket halves a slack track's throw time.
`StepMachines` (stepped by the host each sim tick): a leaking tensioner lets the track go slack again, a
worn sprocket jumps a tooth, an oiled road wheel wears free. The coupling (`Sim/Vehicle/Hitch.cpp`): a worn
eye's play is a dead band, and taking it up clunks.

**Game** (`Source/DeadIron/Fix`):
- `UDIMachineLook` on every truck and trailer: the host steps the rules and publishes what is seen at each
  place (`Readings`: title, words and the board's answer id), never the fault list. The crane
  (`VehicleUpgrades/DITruckCrane`) lifts its pump's share and creeps with a leaking ram; the legs don't come
  down on a stuck valve; a lamp kit with its fuse blown and the compressor with its coupling split are
  `DeadParts`, which `FittedOn` gives no effect (so horns and the tyre kit stop too); a trailer's lamps
  need her plug to pass (`DITruckLamps`).
- `UDIMachineHands` on every player: empty hands show what is seen; the torque wrench held on a tensioner
  slackens or takes it up; the oil can held on the road wheels oils the hubs; a spare carried to its place
  and left clicked is fitted (one not needed is kept).
- **Sounds**, each an extra layer, never replacing hers (the person, 30 Nov 2026): `sprocket_clack`,
  `coupling_clunk` (over her own clunk), `winch_squeal` and `cable_ping` (over her winch's slip), and the
  looping `air_hiss` (`Tools/fix/make_machine_sounds.py`, `Data/Sounds/Workshop`).
- **Models**: every spare is a Blender model (`Tools/tools/blender_machine_spares.py`, which reuses the hand
  tools' builder: `Data/Tools/<id>`, `tools.json`, previews); sold in the parts book (`spare_<id>`).

**Tests.** `SimTest/Machines/machines_test` (each fault dealt, its clue, its mend, the winch on the real
recovery world, a worn sprocket throwing a pivoting track sooner, and the chart worked through for every
suspect); `solver_test` (the board finds every fault on every kind); `-DIMachineTest`
(`Tools/machine_test.ps1`): a Ranger and a Sixty (the Thane's track steps went with her), faults seen and mended through the hands.

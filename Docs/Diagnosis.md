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
(`Tools/machine_test.ps1`): a Thane, a Ranger and a Sixty, faults seen and mended through the hands.

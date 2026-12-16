# Engine faults (fault-finding stage D3)

The engine's air, oil pressure, fuel, a petrol engine's ignition, the engine's health and her cooling, as
faults on real parts with clues a player can see, hear and measure, found on the fault-finding board
(Docs/Diagnosis.md) by tests alone. The plan: the fault-finding board plan's "Added fidelity" table, in
full (the person turned down a cut-down version).

The rule of the whole stage: **a fault is a quantity on a part** (`TruckState::FaultIn(slot, name)`), so it
travels with the part when it comes off (Docs/SparkPlugs.md "Faults travel with the part") and a new part
in its place mends it. Nothing says "she has a clogged air filter": the filter's fault thins her air, and
the black smoke, the lost power and what the tests read all follow from that.

## The parts

Every engined kind but the Thane (whose engine isn't a part) has these as parts of her own, modelled in
Blender (`Tools/vehicles/blender/engine_parts.py`), in her vehicle.json (`"maker": "engine_parts"`), in the
truck sim's slots and in the parts book (`Tools/vehicles/engine_parts.py`, run in CI with `--check`):

| Part | Places | Its fault | What it does |
|---|---|---|---|
| Air filter | airFilter | clogged | less air: black smoke and no power under load |
| Intake hose | intakeHose | split | dirty air hisses in past the filter; dust wears her rings |
| Oil filter (the leaks stage's part) | oilFilter | blocked | the bypass opens: pressure sags with revs, dirty oil wears her bearings |
| Oil pump | oilPump | worn | low oil pressure everywhere, worst hot at tick-over |
| Relief valve | reliefValve | stuck | pressure never rises with revs |
| (her engine) | engine | bearings | worn big ends: a deep knock, low pressure hot |
| Lift pump | fuelPump | weak | can't keep up at full load: she splutters |
| Tank gauze | tankGauze | blocked | starves her at load, many strokes to prime (it stands beside her tank on a bracket, never under it: `beside_tank` in Tools/vehicles/blender/engine_parts.py tries her tank's inner side, its ends, then its outer side; Tools/vehicles/check_fuel_trap.py checks nothing of hers is just over it and that it and the fuel line's bolt on it can be seen and reached) |
| Fuel line | fuelLine | perished | draws air: she runs, then dies; bled, she goes again |
| Injectors (diesel) | injector0.. | dribble | that cylinder misses and smokes black |
| Carburettor (petrol) | carburettor | jet / float / gummed | no power at load / floods / no fuel at all |
| Coil (petrol) | coil | weak / dead | the spark fades hot / no spark |
| Condenser (petrol) | condenser | failed | a weak spark, and her points burn |
| Points (petrol) | points | burnt | a weak spark |
| Rotor arm (petrol) | rotor | cracked | no spark reaches any plug lead |
| Distributor cap (petrol) | distCap | cracked | the spark tracks across it |
| Plug leads (petrol) | lead0.. | bad | that cylinder gets no spark |
| Distributor (petrol) | distributor | timing | timing late: hard to start, gutless, runs hot |
| Cylinder head (the leaks stage's part) | cylinderHead | valve*n*, sticking, gasket*k* | a burnt valve, a sticking valve, a blown gasket between k and k + 1 |
| Thermostat | thermostat | shut / open | boils, bottom hose cold / never warms up |
| Water pump | waterPump | failed | her water barely moves: she runs hot, and it whines |
| Fan belt | fanBelt | slack / snapped | slips (poor charge, hot under load) / drives nothing |
| Hoses | hoseTop, hoseBottom | perished | weep water once she is hot |

The models: turned and swept shapes in her own colours, each on its own pivot with its bolts and grip,
placed from her engine block's painted box, her radiator, fan and dynamo, kept clear of her existing parts
(a mesh clash check) and under her bonnet or lid (ray casts against it). Hoses and leads hang on both ends
(a plug lead on its plug and the cap, the top hose on the engine and the radiator), the water pump and belt
sit behind her fan, the points and rotor under the cap. The parts book sells each (an injector and a plug
lead are one line for every cylinder, like plugs).

## What the sim does

`Sim/Vehicle/EngineParts.h` (definitions in EngineParts.inl, one-line hooks marked "D3" in Engine.cpp):
the air share, the oil pressure, the fuel supply against demand, the spark at the coil and at each lead,
the timing, each cylinder's leak, the belt's drive, the water's flow, the thermostat's opening, the hoses'
weeps, and the extra misses, the harder starting and the lost power they cause. `EngineFaultTuning` holds
the numbers, tuned so each fault shows on its test inside a minute.

The faults themselves (`Sim/Fix/EngineFaults.inl`): how each is dealt (one cylinder by the dealer's random
number for a per-cylinder part) and how present it is; one condition per fault for a new truck. A truck
bought as a **won't-run** is dealt one of the faults that stop her starting that her kind can have
(`WontRunConditions`, `PickCondition`); a **rough runner** has a good chance of one fault that leaves her
running badly (`RoughConditions`, `RoughChance`).

## The tests

`Sim/Fix/EngineTests.h`: the readings, as plain numbers off the truck, and the small classifiers that turn
a reading into the board's answer. The new tools: the **spark tester**, the **timing light**, the
**feeler gauges**, the **test oil gauge**, the **listening rod**, the **thermometer** and the
**compression tester** (the core chart's compression check). By hand and eye: the air filter's element,
the intake hose, the gauze, the carburettor stripped, the cap and rotor, the leads, the belt's give, the
hoses, bubbles in the radiator's neck, the exhaust's beat. Fixing by hand: the distributor turned back to
the timing marks (`SetTiming`), penetrating oil on a sticking valve's stems (`OilValveStems`).

The seven test tools are modelled in Blender with the other hand tools (`Tools/tools/blender_hand_tools.py`,
`Data/Tools/<id>/`): each but the feeler gauges is held like the torch, round a ribbed grip, with what you
read (the gauge, the neon, the display) at the back toward your eye; the feeler gauges round their holder.
Each is a kit item (`Data/Kit/items.json`, a backpack tool) sold on the shop's kit page.

In the game a test writes its own answer on her job card (the board's stage D2 recorder,
`Sim/Diagnosis/Recorder.h`): a test tool held on one of her parts a moment (`PartTest`: the spark tester
on a lead or her coil, the oil gauge on her oil pump, the listening rod on her block, head or water pump,
the thermometer on a hose...), or empty hands on her belt, her hoses or her radiator's neck
(`Diagnosis/DIDiagnosisHands` reads the workshop hands' aim); and a part taken off shows its own fault in
your hand (`EnginePartWatch`: the air filter, the gauze, the oil filter, the relief valve, the oil pump,
the carburettor, the cap and rotor, each lead and injector). SimTest's `recorder_test` does every one.

## Sounds

The faults that make a noise are heard as **extra layers over her own sounds**, never in place of them (the
person: the start sounds "are very good, so keep them and augment additional sound layers over them"):
`Sim/TruckSound/FaultLayers.h`, mixed into her engine voice after her own layers (TruckSound/DITruckSound).
Worn big ends knock once a turn of her crank, louder with load; a sticking valve taps from the top, worst cold;
a failed water pump whines with her revs; a slack fan belt squeals as she revs up; a split intake hose hisses; a
burnt valve puffs in her exhaust's beat. The soundscape added recorded hints on the same terms (Docs/Sound.md "Engine fault
hints"): a dribbling injector's knock, a blown gasket's tick, a weak spark's exhaust bangs, a lean carb's spitting and a
rich mixture's burble. How present each is comes off her parts (`FaultNoises`, Fix/EngineTests.h)
and reaches every machine with her fix view. On a sound truck every layer is silent and adds nothing at all
(SimTest `fault_sound_test`: not one sample of her own sounds changes), and every recorded sound is kept as it is
(retired 10 Dec 2026: every sound is now an ElevenLabs take, `Tools/sound/check_sounds_elevenlabs.py`, Docs/Sound.md).


**The listening rod, heard** (the person, 16 Dec 2026: "when used it does need to make the sound so that we can hear
the difference. This is how we will learn what we are hearing"). While this machine's player holds the rod on one of
her parts (`Diagnosis/DIDiagnosisHands` WatchPartTests, the board's place for it through `Sim/TruckSound/Listen.h`
`ListenAt`), `UDITruckSound::NoteListening` brings that spot up close for that machine alone: her whole recorded
engine (`UDIEngineAudio::SetListen`) and her layers go to a third and dull (700 Hz, `FRodMuffle`), and the faults that
live at that spot come up about four times (`FFaultLayers::SetFocus`): a knock low on the block or sump, a tap and a
gasket's tick at the head or rocker cover, the whine and belt squeal at the water pump, a puff, bangs and burble at
the exhaust, the release bearing and gear whine at the clutch housing (layers left open), the leak and compressor at
the air line. The rest fade back. A healthy spot gives only her muffled engine, the sound to learn the faults
against; a fault she hasn't stays silent however close. It eases in and out over a quarter second. SimTest
`listen_test`.

## On the board

`Data/Diagnosis/engine.json` (written by `Tools/diagnosis/engine_chart.py`): two symptoms of its own (her
oil pressure is low; she never warms up), 24 checks and a suspect for each of the 30 engine faults (the
four that were waiting for parts: the dead coil, dirty points, the cracked cap and the gummed carburettor,
are modelled now). Each check's observer (`Sim/Diagnosis/ObserveEngine.cpp`) does the test as its ask says
(the spark tester with good batteries, the oil gauge with her hot, a pipe cracked with fuel in her tank),
so it reads its own part. Each suspect's expect is the truth: SimTest's `engine_chart_test --expects` deals
every fault on every kind eight times and does every test; the script keeps what isn't a sound truck's
answer, and the test checks it again in CI. The solver finds every engine fault from every symptom on every
kind.

## Help

Diagnose topics `diagnose-ignition`, `diagnose-air-fuel`, `diagnose-oil`, `diagnose-engine-health` and
`diagnose-cooling` (written with the diagnosis rows by `Tools/fix/engine_diagnosis.py`), and the board's
chart pages (`Tools/diagnosis/make_help.py`).

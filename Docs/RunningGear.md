# Running gear faults (fault-finding board stage D4)

Owner: the thread "Add running gear faults and tests" (30 Nov 2026). Plan: the fault-finding board plan's stage
D4 (https://claude.ai/artifact/3eiZ2qH9Y8tmCWRfkv3k1g): charging and lamps, clutch and gearbox, axles and
propeller shafts, brakes, steering and suspension, and the two fluids new to the truck model, gear oil and
brake fluid. Help topics: `diagnose-charging`, `diagnose-clutch-gearbox`, `diagnose-axles`, `diagnose-brakes`,
`diagnose-steering`.

## The rule every fault keeps

Each fault is a fault of a **part** (`TruckState::FaultIn(place, fault)`), so it travels with the part when it
comes off and a new part from the parts book mends it (Docs/SparkPlugs.md "Faults travel with the part"). The
truck sim reads the part's state and the symptom follows from it (Dead Iron's "model, not script"). A sound
truck is exactly as before: every hook returns the healthy value. `SimTest/Vehicle` (Dead Iron's recorded
traces) proves that.

## Where the code is

| What | Where |
|---|---|
| What each fault does in the truck sim | `Source/DeadIron/Sim/Vehicle/RunningGear.h`, `RunningGear.inl` (included at the end of `Truck.cpp`, as `Wading.inl`) |
| The hooks | `Truck.cpp`: steering through the play, spring and damper share, which wheels are driven, brake share, seized shoe drag, bearing drag, `RunningGear::Step` at the end of the step. `Engine.cpp`: the earth's drag on the starter, `AfterCharging`, the clutch's grip and a stuck plate |
| The faults, their dealing and their conditions | `Source/DeadIron/Sim/Fix/GearFaults.inl` (included at the end of `Faults.cpp`); `RunningGearFaults()`, `GearWear`, `DealGearWear` in `Faults.h` |
| The diagnoses (the F1 cheat page and the topics) | `Source/DeadIron/Sim/Fix/GearDiagnosis.inl` (included at the end of `Diagnosis.cpp`) |
| Tests | `SimTest/Fix/gear_faults_test.cpp` |

## The faults

| Fault | Part (place: fault) | What she does | The test that finds it | Fix |
|---|---|---|---|---|
| wornDynamo | charging: brushes | no charge running | meter on the batteries running; test lamp on the dynamo's terminal (dark) | new dynamo |
| deadRegulator | regulator: dead | no charge, dynamo good | meter running (no charge); test lamp on the dynamo (lit) | new regulator |
| overcharging | regulator: stuck | volts high running, batteries boil | meter running: well over 28 V | new regulator |
| blownFuse | fuse0: blown | head and tail lamps both dead | lamps on; test lamp across the fuse | new fuse |
| deadBulb | bulbL / bulbR: dead | one headlamp dark | lamps on | new bulb (from behind the lamp) |
| badEarth | earthStrap: corroded | dim lamps, slow crank, half charge | look at the strap | new earth strap |
| stuckClutch | clutch: stuck | lurches in gear, stalls stopping | drive against the brakes frees it | free it, or a new clutch |
| slippingClutch | clutch: worn | revs rise, no pick-up | stall test in top gear | new clutch (gearbox off) |
| wornReleaseBearing | releaseBearing: worn | squeal with the clutch out | listen clutch in and out | new release bearing (gearbox off) |
| lowGearboxOil | gearbox: low | whine in gear | level plug | gear oil |
| wornSynchro | gearbox: synchro | crunch, jumps out on the overrun | drive | new gearbox |
| wornJoint | joint0 / joint1: worn | clunk on and off the throttle | twist the shaft by hand | new joint |
| rumblingBearing | hub<i>: worn | rumble with road speed, hot hub | feel the hubs, jack, rock and spin | new wheel bearing |
| lowAxleOil | axle1 (axle2): low | whine from the back on the overrun | filler plug | gear oil |
| brokenHalfShaft | halfShaft<i>: broken | no drive (open diff) | jack the rear, in gear | new half shaft |
| leakingAxleSeal | halfShaft<i>: seal | oil inside a rear wheel, drips | look at the backplates | new half shaft |
| wornShoes | shoes<i> (an axle's pair): worn | weak brakes, grinding | drum off, look | new shoes |
| seizedShoe | shoes<i>: seized | drags, pulls, hot drum | feel the drums, turn the wheel | new shoes |
| oilyShoes | shoes<i>: oily | one brake weak, pulls away | drum off, look | new shoes (and the seal) |
| brakeFluidLeak | brakeHose<i>: perished | fluid low, pedal sinks, drips | reservoir, look at the hoses | new hose, fluid, bleed |
| airInBrakes | masterCylinder: air | spongy pedal, weak brakes | pedal feel, reservoir full | bleed |
| wornTrackRodEnd | trackRodEnd0 / 1: worn | play, wanders, knocks | rock the wheel, a mate watching | new track rod end |
| wornSteeringBox | steeringBox: worn | lots of play | rock the wheel, watch the drop arm | new steering box |
| brokenLeaf | spring<i>: leaf | a corner sits low | tape measure to each wheel arch | new spring |
| leakingDamper | damper<i>: leak | bounces on, wet damper | bounce test | new damper |
| wornShackle | shackle<i>: worn | clunk over bumps | jack the frame, watch the spring eye | new shackle |

Wheel `i` is the parts book's numbering less one (wheel0 her front left). Axle `k` carries wheels `2k` and
`2k+1`. `spring<i>`, `damper<i>`, `shackle<i>` are at wheel `i`.

### The numbers (RunningGear.inl, with why)

- A worn dynamo charges nothing; a corroded earth strap leaves 55 % of the charge, dims the lamps by 45 % and
  adds 0.3 of a worn starter's resistance to the crank. An overcharge reads 22 % over her charging volts and
  boils her batteries' health away at 1/2400 a second (about 40 minutes to a spent pair, never below 20 %).
- A worn clutch grips 32 % of its capacity: a Ranger's 68 kW pulls through it only in the low gears. A stuck
  plate holds the clutch fully in (in gear she drives off as the starter turns); in gear with the brake hard
  and the throttle past half for 4 s it lets go with a clunk.
- A worn synchro (over 0.3) jumps out of gear on the overrun above 2 m/s, after 1.5 s at full wear (longer when less worn). A gearbox driven at
  less than half its oil wears its synchros (a full wear in about 10 hours).
- A worn hub bearing drags 60 N m plus 0.4 % of its wheel's load (half as much again on a heavy truck) and
  heats its hub with speed; drums heat with the work of braking (0.45 a second for each unit of brake times
  wheel spin, cooling over 5 minutes) and with a seized shoe (22 % of a rusted-on brake's drag, that never
  wears free).
- Worn shoes bite 25 %, oily shoes 25 %, air in the system takes 45 % off every brake; once the reservoir is
  below 35 % the pedal goes towards the floor and the brakes with it.
- Brake fluid: a perished hose weeps 0.03 ml/s at rest and 1.2 ml/s with the pedal hard down. A half shaft
  seal loses 0.015 ml/s standing and 0.12 ml/s turning, and oils that wheel's shoes as it does.
- Steering play: 4.5 % of full lock for each worn track rod end, 11 % for a worn box. The road wheels follow
  the steering wheel only once it has taken up the slack, and wander within it on the move.
- A broken leaf leaves the spring 55 % as stiff (that corner sits low); a leaked damper keeps 18 % of its
  damping.

## The parts and their models

Every place above is a part of her own: it comes off, is sold in the parts book, and is drawn as a real model.
The models are made in Blender by `Tools/vehicles/blender/running_parts.py` (18 families, heavy for the big
trucks and three quarters the size for the Scout and the Wayfarer, left and right where a part faces a side),
into `Data/Vehicles/_running/`. `Tools/vehicles/running_parts.py` (plain Python; CI runs it with `--check`)
copies them into each kind's `parts/`, writes their vehicle.json entries (`"maker": "running_parts"`), the
parts book's prices and slots (`Data/Shop/prices.json`) and groups (`Data/Shop/shop.json`: a new "Brakes and
steering"), and fails if any place it writes has no model. Run both after changing a model:

    python3.11 Tools/vehicles/blender/running_parts.py      # (Blender's bpy module from pip, or blender -b --python)
    python3 Tools/vehicles/running_parts.py

| Where | Parts |
|---|---|
| Left inner wing (bonnet open) | `regulator`, `fuseBox` with `fuse0` (head and tail lamps) and `fuse1` (work lamps) |
| Right inner wing (bonnet open) | `masterCylinder`, its reservoir see-through so the level shows |
| In the headlamps | `bulbL`, `bulbR` (on the lamp) |
| Back of the engine, low on her right | `earthStrap` |
| Bellhousing (gearbox off first) | `clutch`, `releaseBearing` |
| Each propeller shaft's axle end | `joint<n>` |
| Each wheel (wheel off first) | `drum<i>`, then inside it `hub<i>` and `shoes<i>`; driven rear wheels' `halfShaft<i>` |
| Each wheel's spring | `brakeHose<i>`, `damper<i>`, `shackle<i>` |
| Front axle | `trackRodEnd0` (left), `trackRodEnd1`; `steeringBox` on her right frame rail |

A drum, bearing, shoes, half shaft and track rod end carry `corner` in vehicle.json: the game draws them with
their wheel's hub, turned with its steering (Vehicle/DITruck `Corners`). A forward-control cab with no inner
wings (the Drover) has the electrics and master cylinder beside her engine. Neither trailer nor the Thane on
her tracks takes them.

## In the game

- **Lamps** (Vehicle/DITruckLamps): her headlamps' glass and beams light only where `LampWorks` says (fuse0,
  that side's bulb, the lamp on her) and as bright as `LampBright` (her volts and earth strap), on the host.
- **Drips** (Leak/DILeakSubsystem HostStep): gear oil from a half shaft's seal or a leaking damper, and brake
  fluid from a perished hose, gathered at each wheel and landed under it as the leaks' puddles.
- **Sounds** (Sim/TruckSound/Layers `FLayerFeed::Fault*`, fed by TruckSound/DITruckSound on the host): a worn
  wheel bearing's rumble, a dry gearbox's and a dry axle's whine, a worn release bearing's squeal, worn shoes
  grinding, and a clunk for a worn universal joint taking up and for a worn synchro jumping out. Extra layers
  only: zero on a sound truck, so she sounds exactly as before (truck_sound_test checks it), and the engine
  start sounds are untouched.
- **Dealt by age** (Fix/DIFixComponent HostDeal): `DealGearWear` after the condition, at `ConditionAge`
  (a rough runner 0.6, a dead one 0.85, a wreck 0.97; a new truck and a working one stuck on a job none).
- **Fault-finding board**: `Data/Diagnosis/running.json` (symptoms 300-350, 24 checks) with observers in
  `Sim/Diagnosis/ObserveRunning.cpp`; the solver finds every fault on every kind.

## Fluids

Gear oil (her gearbox, each axle) and brake fluid (the master cylinder's reservoir) are stored as what is
**missing**: the part's fault `low`, 0 full .. 1 dry. So a new gearbox from the parts book comes full, and a
gearbox taken off takes its oil with it. Litres: gearbox 4.5 (heavy) / 2.5 (light), axle 2.8 / 1.6, brake
fluid 0.6 / 0.4. `TopUpGearbox`, `TopUpAxle`, `TopUpBrakeFluid`, `BleedBrakes`. Leaks run onto the ground
through the leaks' `HostSpill` (Docs/Leaks.md): `GearOilLeakAt`, `BrakeFluidLeakAt` by wheel.

## Topping up and bleeding

Two bottles in the Shed Shop's consumables (Data/Kit/items.json, Data/Shop/shop.json), drawn as see-through
bottles like the engine oil's (Sim/Kit/Fluids `OilBottle`, Kit/DIFluidCan): **gear oil** (2 litres, red label)
and **brake fluid** (half a litre, white with a blue label). Four places on her (Fix/DIFixTypes.h
`EDIServicePoint`), each found on her own part's mesh (Fix/DIFixComponent `PointAt`), so a kind with the part
drawn has the place and nothing is listed by hand:

- `GearPlug` on the gearbox's right side and `AxlePlug` on the back of `axle1`: empty hands take the plug out
  (Sim/Fix `SetCap` "gearPlug"/"axlePlug"), the panel shows the level (`GearPlugLevel`, `AxlePlugLevel`), and
  gear oil poured there tops that one up (`Pour` "gearOil": the gearbox when its plug is out, else the axle).
- `BrakeCap` on the master cylinder, under the bonnet: the reservoir is see-through, so its level shows with
  the cap on; off, brake fluid tops it up (`Pour` "brakeFluid").
- `BleedNipple` behind `drum2`: the spanner held there is a one-man bleed (`BleedNipple`, `BleedBrakes`), a
  full bleed in `bleedFull` seconds (8, Data/Fix/fix.json); the panel shows bubbles, then clean fluid. It
  uses fluid from the reservoir and gives nothing when the reservoir is dry.

Pour rates (litres a second): gear oil 0.25, brake fluid 0.12. SimTest gear_faults_test tops up both oils and
bleeds air out; the editor fix test's `running-fillers` step finds the four places and works the plug and nipple.

## Dealt by age

New trucks stay sound. `GearWear(kind, age, random)` picks the running gear faults an old truck has picked up:
none below age 0.5, a chance of one up to 0.8, one or two from 0.8, two or three on a wreck (0.95 and over),
the cheap common ones (a bulb, an earth, low oil, a perished hose) far more often than the big jobs. Only
faults her kind can have (`FaultApplies`). Each also has a condition of its own, for the tests and the
`DI.Fault` debug condition list.

## Not done yet

- The lamp switch as a part (a faulty switch) is left out: the cab's switches are drawn with the cab.
- Brake fluid drips are drawn as the leaks' clear "fuel" puddles (there is no brake fluid colour of its own).

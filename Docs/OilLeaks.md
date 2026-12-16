# Oil leaks you can trace

Stage D3L of the fault-finding board plan. Dead Iron had one oil leak, the engine's fault `leak`, and the
only cure was a new engine. Here each engine is in the pieces that seal oil, each can leak on its own, the
oil shows on the very pieces it is on, and each leak has its own part and its own job to mend it.

Player help: Data/Help/Topics/diagnose-oil-leaks.md. The puddles under her: Docs/Leaks.md.

## Her engine in pieces

`Tools/vehicles/blender/engine_split.py` (Blender, from a script) splits the engine of every kind that has
one (Ranger, Carrier, Surveyor, Scout, Drover, Colossus, Wayfarer) into:

| piece          | slot          | what it is                                                          |
|----------------|---------------|---------------------------------------------------------------------|
| `engine`       | engine        | the block (same id, pivot, eye and bolts as the whole engine was)   |
| `cylinderHead` | cylinderHead  | the head, on the block, under the rocker cover; lifted by its eye   |
| `rockerCover`  | rockerCover   | on the head, its nuts on top                                        |
| `sump`         | sump          | the oil pan under the block, its flange bolts; under the sump plug  |
| `oilFilter`    | oilFilter     | NEW model: a spin-on canister, by hand                              |
| `rearSeal`     | rearSeal      | NEW model: the rear crankshaft seal, behind the gearbox             |

The pieces are Dead Iron's own faces (each triangle goes to the piece it is inside of); where a piece runs
through a joint it is cut on the joint's plane and capped. The engine as Dead Iron drew it is kept in
`Data/Vehicles/<kind>/source/engine.glb`, so the script runs from it each time and twice changes nothing.
The block keeps the whole engine's mass and box as `wholeMass` and `wholeBounds` (the upgrades and the
plugs and drains still place by the whole engine). The Wayfarer's left bank's head and cover come off;
her right bank's stay with the block. The Thane and the Sixty keep Dead Iron's single engine leak, and
their sump plug. A Scout converted to diesel has a whole diesel engine (its pieces are her petrol one's).

The script also writes `Data/Leaks/oil_sources.json`: each piece's main box and where each leak starts
(design frame), for the oil runs below.

## Six leaks, each by its own rule

`Source/DeadIron/Sim/Vehicle/OilLeaks.h` (header only):

| leak            | fault (Sim/Fix)    | on the slot's fault     | leaks                                     |
|-----------------|--------------------|-------------------------|-------------------------------------------|
| sump plug       | `sumpPlugLeak`     | `leak` (washer), `loose`| always, more hot                          |
| oil filter      | `oilFilterLeak`    | `leak` (seal), `loose`  | only running, with her oil pressure       |
| rocker cover    | `rockerCoverLeak`  | `leak` (gasket)         | a little standing, mostly running, revs   |
| sump gasket     | `sumpGasketLeak`   | `leak` on `sump`        | always, more hot                          |
| rear seal       | `rearSealLeak`     | `leak`                  | while her crank turns (cranking too)      |
| head gasket     | `headGasketLeak`   | `leak` on `cylinderHead`| running, under load                       |

Each is a multiple of her kind's leak tuning (`oil.leakStanding`, `oil.leakRunning`). Their total is what
her oil level loses (`OilLeakShare`), so the drips and puddles (Sim/Leak) still match the dipstick. A piece
off her leaks nothing of its own.

- The rear seal's oil soaks her clutch: fault `oily` on her clutch (or her gearbox where she has no clutch
  slot), rising with the oil let by. A soaked plate holds 45 % of its torque (`ClutchGrip`, with D4's worn
  plate on top).
- The head gasket's oil goes into her coolant: `SystemsState::OilInCoolant`, 0 clean .. 1 thick brown
  sludge under the radiator cap. Draining her water right out takes it with it.
- An old save's single engine leak becomes a sump gasket leak where she has a sump.

Dealing: each fault is dealt on an estate wreck (plug and filter: loose or worn, half each). A truck ordered
from the parts book that is older or rougher is more likely to come with one or two leaks, mostly the cheap
ones (plug, filter, cover); a new one never.

## The oil on her: runs, fresh and grime

`Source/DeadIron/Sim/Leak/OilRuns.h`:

- **The runs.** Each leak's oil runs down by gravity over the pieces' boxes in her own frame: on a top face
  to the nearest edge (or the way she leans), down a side to its bottom edge, then onto a piece just below
  (or creeping along an underside to a narrower one), or it drips. A rocker cover leak wets the cover, the
  head, the block and the sump; a head or sump gasket wets a band right round its joint as well. The down is
  the world's, so a truck on a slope runs differently. The drip is the run's lowest point.
- **Fresh and grime.** For each leak, how far down its run fresh oil reaches (dark, mirror-glossy) and how
  far old grime does (black, matte, dusty). Fresh grows with the oil let out since the run was last wiped
  (63 % of the run after 0.06 l); standing dry, it cakes into grime over about five game hours.
- **Rag and degreaser.** The rag on one piece wipes every run over it clean; the degreaser cleans them all.
  So after a wipe and a minute's running, the top of the fresh oil IS the leak: the board's "highest wet".
- Saved and sent as 12 bytes (6 leaks x fresh, grime).

## Drawn on her (Unreal)

- **Host** (`Leak/DILeakSubsystem` HostStep, `OilRuns` StepTruckOil): each truck's six leaks let out their
  litres, her oil grows and dries by the game clock, and is kept on her pieces' records (saved, and it goes
  with a piece taken off). While she has any oil on her it is sent with her leak rates
  (`FDILeakTruckNet::Oil`, 12 bytes, and `OilFrom`, the leak dripping hardest).
- **Every machine** (`Leak/DIOilLook`, `DILeakSubsystem::DrawOil`): her runs are traced with the world's
  down in her frame (again as she tilts about 3 degrees), and each piece's share (`LookOn`: up to four
  stretches and two joint bands) is set on its materials as plain parameters (`OilOn`, `OilA0..3`,
  `OilB0..3`, `OilFresh`, `OilGrime`, `OilBand0..1`), in the piece's own frame, again each second while
  she has oil. A clean piece's materials are never touched; a piece that comes clean is drawn clean once.
- **The material** (`Tools/oil/oil.hlsl`, wired in by `Tools/oil/oil_nodes.py` after the water's marks in
  `Tools/ue_build_vehicle_materials.py` and `Tools/ue_build_workshop.py`): capsules round each stretch with
  a ragged edge; fresh oil dark amber-brown and mirror-glossy (roughness 0.06), grime caked matt black
  (0.9) and hiding the metal. One surface: no decal, no extra draw, no z-fighting.
- **Drips**: her oil drops fall from the foot of the run of the leak dripping hardest
  (`UDILeakSubsystem::OilDripAt`), not always her sump.

## The rag, the degreaser and the seals (in game)

| thing           | kit id          | what it is (Blender: `Tools/tools/blender_hand_tools.py`)      | how it is used                                   |
|-----------------|-----------------|----------------------------------------------------------------|--------------------------------------------------|
| rag             | `rag`           | a red shop rag, folded and oily                                | hand tool: Left mouse on a piece wipes it        |
| degreaser       | `degreaser`     | an orange aerosol can                                          | hand tool: hold Left mouse on her engine 2 s     |
| copper washer   | `copperWasher`  | a small printed box                                            | endless: always fitted as the sump plug goes in  |
| rocker gasket   | `rockerGasket`  | a cork gasket rolled in a card tube, red caps                  | endless: always fitted as the rocker cover goes on |
| sump gasket     | `sumpGasket`    | a fibre gasket rolled in a card tube, blue caps                | endless: always fitted as the sump goes on       |
| head gasket set | `headGasketSet` | a flat box with a strap handle (a steel gasket doesn't roll)   | supply: as the head goes on                      |

The rag and degreaser are `Leak/DIOilHands` (added to every player by the leak subsystem; claim "oil").
The seals are used by `Workshop/DITeardownComponent::HostFit`: as a piece goes back on, `OilLeaks::Refitted`
does up a loose plug or filter, and mends its leak if the fitter (its holder, else the nearest player) has
the seal kit (`SealKitFor`) in pack or hands, which `UDIKitComponent::HostUsePacked` then uses up. Copper washers and the
rocker and sump gaskets are endless (`SealKitEndless`; the person, 16 Dec 2026): always fitted, never used up, not sold. Each
model's hold passes `grip_test`; each is sold (Data/Shop/shop.json consumables, prices.json kit) and
checked by `Tools/ci/check_models.py`.

How she is found: `DIShedSubsystem` deals `DealAgedOil` on a truck ordered older or rougher.

## Mending each

| leak         | part from the parts book | how                                                            |
|--------------|--------------------------|----------------------------------------------------------------|
| sump plug    | copper washer (kit)      | loose: undo and do up; worn: refit the plug with a washer in kit |
| oil filter   | oil filter               | loose: off and on by hand; worn: a new filter                  |
| rocker cover | rocker cover gasket (kit)| cover off and on with the gasket in kit                        |
| sump gasket  | sump gasket (kit)        | drain, sump off and on with the gasket in kit, refill          |
| rear seal    | rear seal; clutch plate  | gearbox out, new seal; a soaked clutch plate replaced          |
| head gasket  | head gasket set (kit)    | cover off, head off (crane), back on with the set; flush water |

## Oil you spray (the oil can)

The person (16 Dec 2026): "oil is hard to see against rust". Real oil on rusty steel isn't seen by its colour:
it WETS the rust (dark, its own colour deepened, as wet earth is) and it SHINES (a thin film is mirror-smooth,
so lamps and sky show in it). So where the penetrating oil can's jet lands (`Kit/DIOilSquirt`, 1.5 ml a
second, every player's can as each machine sees it), `Leak/DIOilSpots` wets the part it met:

- **The rules** (`Sim/Leak/OilSpots.h`, plain C++): up to four spots a part, each a capsule in the part's own
  frame from where it landed down its run. It spreads 18 cm2 a millilitre up to 9 cm across; past that, on a
  steep face, the rest runs down (up to 28 cm); a hit near a spot or its run joins it. The gloss soaks away
  (half-life 150 s), the darkening far slower (25 min). Only a rough, porous surface darkens (rust, blasted
  steel, primer); on gloss paint it is a sheen.
- **The look** (`Tools/oil/oil.hlsl`, the spots after the leaks; `WetLook` in OilSpots.h is the same sums):
  wet rust about a third as bright and more saturated, a faint amber, roughness 0.12 fresh (smoother glitters off rust's fine relief) and 0.40 soaked,
  a little tide line at its edge; over bare metal a dielectric film. Parameters `OilSpotOn`,
  `OilSpotA0..3` (xyz, half width), `OilSpotB0..3` (run foot, gloss), `OilSpotDark` on every truck and
  workshop material (`Tools/oil/oil_nodes.py`), so it moves with the part and never z-fights. Looks only:
  not sent, not saved.
- **The jet** itself is a clear deep amber (`FDIOilSquirt::OilColour`), drawn by `NS_DIOilSpray`
  (Docs/WorkshopFx.md).

## Finding them on the board

`Data/Diagnosis/leaks.json` (order band 200-249) gives the six suspects on the core symptom
`on-the-floor`, with checks: under her (core), where the drip falls, the highest wet part after a wipe and a
run, whether it leaks standing, the radiator cap, and the clutch. Their observers are in
`Source/DeadIron/Sim/Diagnosis/ObserveLeaks.cpp`, and the solver proves every leak is found on every kind.

## Tests

`SimTest/Leak/oil_leak_test`: every rule, the totals against the level and the drips, the clutch and the
sludge, old saves and whole engines, dealing, every kind's runs (levelled and leaning), fresh, grime, the
rag, the degreaser and the bytes. `SimTest/Diagnosis/solver_test` proves the charts.

`SimTest/Leak/oil_spot_test`: sprayed spots grow, run, join, make way, soak in and go; the wet look against
rust (under half as bright, deeper, mirror-glossy fresh, satin soaked) and on gloss paint.
`Tools/workfx_test.ps1`'s `workfx:oilwet`: the can's oil on a rusty wing, measured off the screen under a
lamp at the reflection: its median at most 0.6 of the dry rust's (lamp off) and its glint (lamp on) 1.5 times or more, aimed at the rustiest patch in view.

`Tools/oil_test.ps1` (`-DIOilTest`, PC, hands off): a Ranger with an old weeping rocker cover: the oil sent,
drawn on her cover and down her block (her clean filter left alone), dripping from its run's foot; the rag
wipes the cover's run; mended and degreased, she is drawn clean again.

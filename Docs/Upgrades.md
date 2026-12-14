# Shed upgrades

Owner: the shed upgrades thread ("Build shed upgrades"). Folders: `Source/DeadIron/Sim/Upgrades`,
`Source/DeadIron/Upgrades`, `Data/Upgrades`, `SimTest/Upgrades`, `Tools/upgrades`. Player side: help
topic `upgrades`. Plan: the contract plan's "Shed upgrades: what the money is for".

The person's ask (2026-11-28): "Please also add upgrades for our shed which is why we are earning money.
There can be a lot of simple upgrades for us." Contracts pay into the team's purse (the contract core,
`Source/DeadIron/Contracts`), and the purse buys upgrades at the noticeboard's **Upgrades** page. Each
upgrade is shared by the whole team, stands in the shed as a real object once bought, does something,
and is saved with the game.

## The catalogue

`Data/Upgrades/upgrades.json`: 39 upgrades, all on sale, in seven groups (comfort and light, tools and bench,
lifting, stores, finding work, fleet, rooms behind). Each has a price (whole pounds), a stage of the
contract plan (`c0` now, `c1`..`c5` later), `built` (on sale now) and `needs` (upgrades owned first).
Every row of the plan is built now. Any not built (`built` false) would not be listed on the page at all (the person's 0.5.2 test: listed with a price and no Buy, they read as refusing to be bought); they appear once `built` is true. Further vehicles aren't upgrades:
the core's Vehicles page sells them.

On sale now (stage C0), with what each does in the game:

| Upgrade | Price | Needs | What it gives |
|---|---|---|---|
| Better lamps | £180 | | Four fluorescent fittings under the roof with their own light, on the shed's switch |
| Yard floodlight | £150 | | Two floodlights over the open front lighting the yard, on the shed's switch |
| Wall clock | £40 | | `use` "clock": looked at, Work puts the estate's clock on to the next whole hour and Interact on a day (`UDIUpgradeSubsystem::HostUse`, "<id>:day"); its two hands are made and turned by the subsystem |
| Workbench | £250 | | The bench to lay things on (the charger and tool board go on it); a booster pack always to hand by it |
| Tool board | £120 | Workbench | The pegboard of hand tools over the bench: bolts turn twice as fast within 15 m (`boost` "bolt") |
| Battery charger | £200 | Workbench | A charger on the bench and a charged pair by it; its clamps and switch charge a flat pair (Docs/Fix.md) |
| Heavy lift trolley jack | £300 | | `jackTonnes` 20 within 18 m (the hand jack is 4 t: Sim/Vehicle/JackPlaces JackLoadTonnes, HandJackTonnes) |
| Axle stands and engine stand | £150 | | All four axle stands and the engine stand (none stand in a new shed): a truck within 15 m can be held up at four places at once, not two (`boost` "stands") |
| Creepers | £60 | | Two mechanic's creepers (`creeper`, Tools/upgrades/blender_kit_models.py), tagged in `layout_upgrades.json`: carried as shed equipment (`Data/Gear/gear.json`) and lain on (`Lie/DICreeper`, Docs/Lie.md). Like the press and the lights, it has no tap, boost or use: it works in its own area |
| Mechanic's platform | £90 | | A steel step-up stand (`work_platform`, Tools/upgrades/make_upgrade_models.py, collide complex so its 25 cm treads are walked up): carried as shed equipment and set beside a big truck's wing, its deck 0.75 m up puts the eyes over a lorry's engine bay (the person, 7 Dec: climbing on top "is a bit challenging, and daft"). Checked by bay:platform (Vehicle/DIBayTest). No tap, boost or use: it is stood on |
| Work lights | £160 | | The three portable lights: no prop in the layout, `UDIWorkLightSubsystem` stands them from `Data/Lights/placed.json` once owned (test runs have them from the start) |
| Generator | £240 | | The small generator (our own model, `small_generator`; the Poly Haven scan before it was a static part): carried out with the work lights to power them in the field (`ADIWorkPower`, Docs/Lights.md). The welder's arc trips it |
| Field generator | £900 | | An ex-army 6 kW set (`field_generator`): carries the welder and the lights out on a job (Docs/Weld.md) |
| Compressor and air line | £600 | | Bench/ADIAirCompressor: 3-pin plug (DIWorkPower), red switch, tank 0..8 bar (Sim/Bench/Air). With 4 bar or more the `air` boosts work: tyre pump x4 within 18 m |
| Shelving grade 1 | £160 | | The west and back racks, empty (the person, 2026-11-30: "delivered empty (not with objects on it)"); `holds`. No kit is laid by them any more (the person, 2026-12-03: straps and ropes are their own upgrade) |
| Shelving grade 2 | £220 | Shelving grade 1 | The two narrow racks by the fault board and two along the east wall, `holds` |
| Shelving grade 3 | £400 | Shelving grade 2 | The pallet racking by the front (`parts_racking`), three decks deep, `holds`. An old save's `parts_racking` loads as this (`Renamed`) |
| Straps and ropes | £180 | | `recovery_rack` on the west wall; a tree strap, a kinetic rope and a shovel laid under it (`DIUpgradeTap_recovery_kit`), or in the store shed once that's bought |
| Store shed | £900 | | `store_shed` in the yard by the west wall, walk-in, doors open: `stores` the plank, strap, kinetic rope and shovel, so their to-hand spots move into it (`DIUpgradeTap_store_shed`, `FOwned::TapPlace`) |
| Test plate shed | £250 | | `test_shed` on the west wall outside: a steel plate laid on its bench (`DIUpgradeTap_test_shed`) and a rusty Ranger wing to blast, prime and paint (`TickTestPanel`, tag `DITestPanel`), each laid again once gone |
| Oil drum | £140 | | One drum (the person, 2026-12-03: "only one oil drum"); a can of engine oil always to hand on it |
| Roof gutters and water butt | £120 | | A gutter along the front, a downpipe and a butt at the corner; a can of water always under its tap |
| Diesel bund and hand pump | £450 | | A bunded tank (`fuel_tank`) outside under the east eaves, pushed about as shed equipment; a full jerry can stands on the ground beside it (`tapBeside`: `BesideOf`, following it when pushed) |
| Petrol bund | £450 | | A red bunded petrol locker (`petrol_bund`) by the diesel; a can of petrol beside it (`tapBeside`) |
| Timber stack | £100 | | Planks and blocks; a plank always to hand on the stack |
| Workshop radio | £180 | | The `shed_radio` on the office desk (a red 1970s portable, `Tools/shed/make_shed_models.py`, 2026-12-09) plays SomaFM's internet stations (`Upgrades/ADIShedRadio`, ported from Torque Shed: `Sim/Radio/RadioStream` with minimp3, each machine streaming it). `use` "radio": Work switches it on (reading the forecast) or off, Interact the next station; on/off and the station replicate on `ADIUpgradeState`. Its volume: Settings, Sound, Radio. An old save's `weather_glass` loads as this |
| Panel beating kit | £250 | Tool board | Hammers and dollies on a board by the bench (`panel_kit`): every body hammer tap within 15 m takes twice as much (`boost` "dent", `Repair/DIRepairHands::ServerTap`) |
| Impact wrench | £450 | Compressor | The impact wrench in hand (kit tool `impactWrench`, `needs` this upgrade) on the hose reel over the compressor (`impact_reel`, 10 m): with air in the tank it undoes bolts six times as fast as the torque wrench and runs them in to 70% of their torque, for the torque wrench to pull up (`boost` "boltOut" x6, `air`; 0.13.0 playtest: before, the torque wrench itself went four times as fast) |
| Welder | £700 | Workbench | The welding cart (the shed's own, tagged), a machine of its own: plugged in, it welds steel plates over rust holes (`Weld/ADIWelder`, Docs/Weld.md). Carried out on a truck |
| Parts washer | £350 | Workbench | Bench/ADIPartsWasher: a part laid in its tray, its pump on, scrubbed with the brush (FDISprayJob wash mode, M_SprayCoat `Wash`): the grime comes off where scrubbed, all of it at 80 % (the parts book's trade reads grime) |
| Truck tyre changer | £900 | Compressor | Bench/ADITyreChanger on `tyre_changer`: a wheel (loose part `wheel*`) laid on its turntable, then its column's buttons in order (Sim/Bench/Tyres: Clamp, Bead 3 s, Turn 4 s off, Turn 4 s on charging £60, Inflate 3 s, Clamp): its `tread`, `perished` and `noTyre` faults go. Tread wears on the truck (Truck.cpp, BaldKm 160) and costs grip. A `tyres`-slot vehicle upgrade is refused (FitRefusal) without it |
| Fourth wall and doors | £1500 | | Clad piers and a header across the open front and two working roller doors meeting on the barn's own front column (`fourth_wall`, a barn-frame model; the doors are `Upgrades/DIRollerDoor`, Docs/RollerDoors.md): bare steel within 15 m flash-rusts four times slower (`boost` "dry", `Workshop/DITeardownComponent`'s weathering wait) |
| Lean-to | £2500 | | A tall timber lean-to on posts against the east wall (`lean_to`), 9 m long and 5.4 m out, its beam at 3.6 m to walk and drive under (complex collision): `boost` "dry" x4 within 4.5 m |
| Hardstanding | £1800 | | Concrete across the shed's whole frontage, 24.4 x 4 m, its top 2 cm over the levelled yard with bevelled front and ends (`make_layout.py` checks the item's `flush`: top within 2.5 cm, spans the frontage). 0.11.0's 6 mm slab was drawn over by the ground ("nothing happened"): now the host also levels the dig's ruts under it when it's laid (`FirmGround`), and `upgrade_test` checks a look down at its middle meets the slab. `firm`: no softness under it |
| Overhead hoist | £2500 | | The hoist and its remote, already in the shed, now an upgrade (`unlocks` "hoist"): `ADIOverheadHoist` and `ADIHoistRemote` adopt themselves (`Adopt`), and `UDIHoistHands` refuses the remote until it's bought |
| Inspection pit | £3000 | | The pit (`unlocks` "pit"): until it's bought, chequer plate covers it (`pit_cover`, `instead_of`) |
| Base CB with a tall aerial | £500 | | `cb_aerial` up the back wall outside: the director's CB deals reach 1.4 times a tier's reach (`DealExtras::CBFar`) and the call-ins' wedges are 0.8 as wide (`Radio::SetClear`) |
| Direction-finding loop | £800 | Base CB | `df_loop`, an industrial roof unit (ballast frame, lattice mast, rotator, loop) on the barn roof: wedges and the cabs' bearings half as wide |
| Wall map | £150 | | `wall_map` on the west wall: the chart (`Chart/SDIChart`) plots each job not yet found in green, a ring where its latest call-in and every bearing on it agree (`DeadIronRadio::Plot`), on every machine |
| CB set for each truck | £300 | Base CB | The cabs' sets (`UDIDirectorSubsystem::ShowCabSets`) shown, and `AtSet`/`InCabAway` true in a cab, only once it's bought (with no upgrades in a world, as before). No shed prop |
| Wash-down bay | £2500 | | The pressure washer (`pressure_washer`, Tools/washer) and the wall hose that feeds it, tagged. The washer works itself (Docs/Washer.md): its 3-pin plug into a socket or generator, its gun taken from the holster, the jet held on a truck washes her where it hits; at 80% clean the rest comes off (`UDIWetSubsystem::HostHoseDown`) |

No prop is there for show (the person, 2026-11-30: "everything we upgrade and buy must have a purpose and not just be decoration"): the bench's vice, toolbox, cans and sprays, the tool chest, the pillar drill, the ladder, the crowbar, and the free clutter (clock, power box, gas bottle, bin, boots, broom, sledgehammer, spade) were taken out of the shed's layout.

Dropped from the contract plan's forty (the person, 2026-11-30, "please work through the whole plan for the
upgrades"; told in the thread): the engine crane (the parts book sells it), the winch cable and winch motor
(each truck buys them as vehicle upgrades, Docs/VehicleUpgrades.md), the concrete floor (the shed's floor is
concrete already) and the second bay (the shed has three painted bays). The second tool set became the panel
beating kit (two players could always spanner at once).

"Always to hand" (`taps`): the host keeps one of that kit laid at the upgrade's spot; when it's taken
away (more than 1.5 m), another is laid 5 s later. Nothing piles up: a spot with one already there is
left alone.

## In the shed

`Data/Upgrades/layout_upgrades.json`, merged into the sheds' layout by `Tools/shed/make_layout.py`
(`with_upgrades`) and checked with it (clear boxes, walls, overlaps, tops, z-fighting):

- `tag`: props already in the shed that belong to an upgrade (the bench and its things, the shelves and
  what's on them, the drums, the compressor). They get the actor tag `DIUpgrade_<id>`.
- `items`: each upgrade's new props, tagged the same, and its spots (`DIUpgradeTap_<id>` markers) where
  its kit is laid. An item with `instead_of` stands in an upgrade's place until it's bought (the pit's cover
  plates, the rooms' boarded doorways): tagged `DIUpgradeNot_<id>`, shown with collision only while the
  team doesn't own it. `with_upgrades` runs after the rooms are merged, so it can tag their fittings.

The estate's shed is the yard's, so it takes the same. Every prop of an upgrade the team doesn't own is
hidden with no collision; buying it shows them on every machine.

New props: Poly Haven scans (CC0: `mounted_fluorescent_lights`, `security_light`, `barrel_stove`,
`vintage_electric_kettle`, in `Data/Shed/polyhaven.json`), torque-shed-ue's `shed_radio`, and our own
(`Tools/upgrades/make_upgrade_models.py` → `Data/Upgrades/Models`: the gutter and butt, the fuel tank and
pump, the battery charger, the trolley jack, the timber stack, the weather glass, the stove's flue). Ours
are built like the shed's own models, real sizes with slots named by torque-shed's material keys, so
`Tools/shed/ue_shed.py` gives them the same scanned surfaces as every other prop; the generator proves
no two faces z-fight, and CI checks the committed models are what it makes.

The workshop kit (7 Dec 2026, after the person's reference pictures) is modelled in Blender instead:
`Tools/upgrades/blender_kit_models.py` (helpers in `blender_kit.py`: bevelled boxes, plates with holes,
turned and swept shapes) builds the creeper, the modular workbench (drawer cabinets, pegboard, wall
cabinets), the battery charger, the heavy lift jack, the air compressor (`air_compressor`, now the shed's
compressor prop), the air impact wrench, and the parts washer (as placed, lid open; and `parts_washer_tank`
+ `parts_washer_lid`, its origin on the hinge, for an opening lid). Run it with pip `bpy` 5.3 in a
Python 3.13 venv; `--preview` renders `Saved/KitPreviews/<id>.png`. It writes the same meshkit glbs
(same frame, slots and UVs, so nothing changes in the import) and `Data/Upgrades/Models/kit_points.json`:
each model's named points in cm (prop frame) for the gameplay still to come: the compressor's Switch,
CouplerA/B and Plug, the wrench's Grip, Drive and Inlet (the hose's end), the washer's Tray, Switch and
Hinge, the charger's points (as `Charger/DIBatteryCharger.cpp` has them). CI can't run bpy, so
`make_upgrade_models.py --check` checks these as committed (there, materials.json slots, no z-fighting).
Sizes the game uses were kept: FCreeper, the charger's points, the bench's 0.90 m top and back.

## Code

| Code | What |
|---|---|
| `Sim/Upgrades/Upgrades` (plain C++, `SimTest/Upgrades`) | The catalogue (reads and checks `upgrades.json`: ids, prices, needs, stages, no circles), the team's owned set, `CanBuy` with the reason in words, boosts, taps, the save's bytes |
| `Upgrades/UDIUpgradeSubsystem` | Every machine: the catalogue, the props by upgrade (actors tagged `DIUpgrade_<id>`), shows the owned ones' props and hides the rest (no collision), lights them (`light`: fluorescents and floodlights on the shed's switch, the stove's flickering glow), `Boost(World, What, At)`. Host: `HostBuy` (the rules, then the contract core's `HostCharge`, label "Shed: <name>"), `HostGrant` (the shop's later Shed aisle, or a test), `HostUse` (the stove, the wireless), keeps the kit to hand, gives every character its `UDIUpgradeHands`; registers the board's page and the save's `upgrades` section |
| `Upgrades/ADIUpgradeState` | One per level, spawned by the host: replicates the owned ids; every machine's subsystem applies them |
| `Upgrades/UDIUpgradeHands` | A player's hands: the page's Buy goes to the host (`ServerBuy`, checked within 6 m of a board) and the host's answer comes back on the prompt line and the page; looking at the stove or the wireless, the prompt says what **E** / **A** does there (`ServerUse`) |
| `Upgrades/SDIUpgradesPage` | The noticeboard's **Upgrades** page (`Shed/DIBoardPages`, order 30): on sale first by group, each with what it gives and **Buy £n** (greyed with the reason when the team can't afford it), "In the shed" when owned, "needs the X first". Upgrades not built yet aren't listed. Built again when the owned list or the purse changes |
| `Upgrades/ADIUpgradeTest` | The hands-off check (below) |

Other areas ask for a boost where their work happens: `Workshop/DIWorkshopHands` multiplies the jack's
pumping by `Boost("jack", where the player stands)`, `Fix/DIFixHands` the tyre pump's by
`Boost("tyrePump", where the truck is)`, the bolt's hold time by `Boost("bolt", where the player stands)`;
`Workshop/DITeardownComponent::HostJack` lets a truck be held up at `2 x Boost("stands", where she is)` places.
The radio and board upgrades work through `Director/UDIDirectorSubsystem::ApplyUpgrades` (host, each step, when
the owned list changes): `Director::SetExtras` over director.json's numbers and `Radio::SetClear`.

## Co-op

The host owns the list. A guest's Buy is a server call that the host checks (near a board, the rules,
the purse) and charges; everyone's shed changes together through `ADIUpgradeState`. Interact at the stove
and the wireless is asked of the host too. The stove's wait for morning moves the one clock everyone
shares, so it needs every player at the stove.

## Save

The save's `upgrades` section: the owned ids, one a line. An id a later build no longer has is dropped.

## Checks

- `SimTest/Upgrades`: the real catalogue holds together, every upgrade on sale stands in the shed, the
  kit it keeps to hand is real kit, buying follows the rules, the save round-trips.
- The **Shed** workflow: `make_upgrade_models.py --check` and the merged layout's check.
- `-DIUpgradeTest[=host|guest]`, `Tools/upgrades_test.ps1` (two copies on one PC, about 3 minutes): the
  props are there and hidden; (the cover plates and boarded doorways standing); the page lists every one on sale with a Buy for each that needs nothing;
  the host is paid and buys every upgrade on sale, the purse going down by their prices, a second buy
  and a later stage's refused; their props show with collision; the lamps, floodlights and stove light
  and the switch puts the lamps out; the jack is twice and the pump four times as fast by their props
  and not 100 m off, and the shed tools' and the dry places' boosts hold; every kit kept to hand is laid, and laid again 5 s after it's taken; the wireless
  gives the forecast, the parts washer cleans a part and the wash bay's pressure washer stands ready with its machine (the washing itself is -DIWashTest's, Docs/Washer.md); at 22:00 the stove refuses with the guest away and waits to 7:00 with everyone
  there; the save's text loads back the same; the guest sees every one in its own shed. Lines
  `DI TEST PASS upgrades:<step>`; ends `UPGRADES TEST: PASS`.

## On the PC

After `Tools/shed/ue_shed.py` (which places the upgrades' props with the shed's, tagged), nothing more:
the game hides and shows them. `Tools/upgrades_test.ps1 -Editor ...` or `-Game <exe>`.

## 2026-12-03 playtest changes

The person's shed and yard list from 0.11.0: the tyre rack and the wall hose are gone ("do nothing"); the
stove and kettle became the wall clock; the Better lamps are eight `shed_tube` battens spread under the
roof, their tubes (slot `led_white`) glowing with their lights (`UDIUpgradeSubsystem::ShowLights`); the
yard floodlights are `yard_floodlight` on their own switch (a light's `"switch": "yard"`, the prop tagged
`DIYardSwitch` beside the shed's switch, `ADIUpgradeState::YardLightsOn`, on when a game starts, not
saved); the gutter hangs on the roof's front edge with a downpipe round the corner to a new butt against
the west wall; the timber stack stands outside the west wall; the hardstanding is half as deep (4 m); the
workbench is `workbench_drawers`, tagged `DIShelf` so things are put down on its top. Planks lie on built
floors and stack (`UDIRecoverySubsystem::PieceSettled`, `PlanksUnder`).

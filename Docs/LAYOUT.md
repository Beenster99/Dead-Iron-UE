# Folder layout and who owns what

Dead Iron UE is built by several Claude threads working at once, each on its own branch from `main`.
Each area below has one owner; change someone else's area only through a small, separate pull request
that says why. Everything merges to `main` through a pull request once it builds and its own checks pass.

| Path | What it is | Owner |
|---|---|---|
| `DeadIron.uproject`, `Source/*.Target.cs`, `Source/DeadIron/DeadIron.Build.cs`, `Source/DeadIron/DeadIron.*` | Project, targets, module rules | Foundations |
| `Config/` | Engine, game, input and packaging settings | Foundations |
| `Source/DeadIron/Net/` | Sessions, host and join, UPnP, EOS friend codes, build version check | Foundations |
| `Source/DeadIron/Game/` | Game mode, player controller, first-person character, player state | Foundations |
| `Source/DeadIron/UI/` | Title menu, pause menu, HUD; `DIPrompts` is the one band of hints and prompts above the hot bar that every area adds its lines to | Foundations |
| `Source/DeadIron/World/` | Level actors that aren't one system's own | Foundations |
| `Source/DeadIron/Sim/Vehicle/` | The truck sim, plain C++ (no Unreal types), ported from Dead Iron's `src/sim`, wading included (`Wading.h`) | Truck sim |
| `Source/DeadIron/Sim/Wade/`, `Source/DeadIron/Wade/` | People on foot in water: slowed, pushed by the current, swept off (Docs/VehicleSim.md "Water") | Truck sim |
| `Source/DeadIron/Vehicle/` | The Unreal side of the truck: the actor that steps the sim and draws it | Truck sim |
| `Source/DeadIron/Sim/Bike/`, `Source/DeadIron/Bike/`, `SimTest/Bike/`, `Data/Bikes/`, `Tools/bikes/`, `Docs/Bikes.md` | The motorbikes: Torque Shed's riding sim on a Chaos body, the lean-to, the rider (Docs/Bikes.md) | Motorbikes |
| `Source/DeadIron/Sim/Race/`, `Source/DeadIron/Race/`, `SimTest/Race/`, `Docs/Race.md` | Point to point races on bikes: design on the map, countdown, results, awards, replay, ghost (Docs/Race.md) | Motorbikes |
| `Source/DeadIron/Sim/Smooth/`, `SimTest/Smooth/`, `Source/DeadIron/Vehicle/DISmoothTest.h/.cpp`, `Tools/smooth_test.ps1`, `Docs/Smooth.md` | Smooth driving on screen: the fixed tick drawn between its steps, the chase camera's lag, and the checks at speed (Docs/Smooth.md) | Smooth driving |
| `Data/Sim/Vehicles/`, `Tools/vehicle_sim/` | The truck sim's tuning as JSON, and the recorder that makes it and the traces from Dead Iron (Docs/VehicleSim.md) | Truck sim |
| `Source/DeadIron/Sim/Ground/` | The dig map and ruts, plain C++ | Ground |
| `Source/DeadIron/Ground/` | The Unreal side of the ground: the deforming mesh near the trucks | Ground |
| `Tools/ue_build_ground.py` | Editor Python that makes the ground's rut materials (MPC_Ground, MF_GroundPatchHole, M_GroundPatch) | Ground |
| `SimTest/` | Plain C++ tests (CMake, no Unreal). One folder per area, see below | Each area its own folder |
| `Tools/ue_build_*.py` | Editor Python that builds the levels (`ue_build_yard.py`: the grey-box yard) | Foundations |
| `Tools/env/`, `Data/Env/` | Environment generators and models (from torque-shed-ue and FredDibnah): `Data/Env/FredDibnah`, `Data/Env/TorqueShed`, see `Docs/env.md` | Environment assets |
| `Tools/vehicles/`, `Data/Vehicles/`, `Data/Sounds/` | Dead Iron's truck models and sounds | Vehicle models and sounds |
| `Tools/vehicles/blender/`, `Data/Vehicles/boxtrailer/`, `Data/Sim/Vehicles/boxtrailer.json`, `Source/DeadIron/Sim/Vehicle/Hitch.*`, `SimTest/Trailer/`, `Source/DeadIron/Trailer/` | The box trailer: her Blender model, her tuning, towing on a tow hook (the hitch, stepped by the truck subsystem), her load (Docs/Trailer.md) | Box trailer |
| `Tools/tools/`, `Data/Tools/`, `Docs/Tools.md` | The hand tools' models: made in Blender from a script, baked to one PBR texture set each, with LODs, and imported to `/Game/Tools` (Docs/Tools.md). Drawn by `Kit/DIKitItem.cpp` (`ModelOf`, `ViewOf`) | Hand tools |
| `Tools/map/`, `Data/Maps/`, `Source/DeadIron/Sim/Map/`, `Source/DeadIron/Map/` (except `DIFoliage*`), `SimTest/Map/` | The estate map: LiDAR ground, tracks, burns, sites, the map's level builder (Docs/Map.md) | Map |
| `Source/DeadIron/Map/DIMaps.*`, `Source/DeadIron/Sim/Map/MapPack.*`, `SimTest/Map/map_pack_test.cpp`, `Data/Maps/*/map.json`; later `Tools/mapbaker/`, `Source/DeadIron/MapBaker/` | Map packs and the map baker players run in the game: baking a real place, drawing a baked map, sending it to joiners (Docs/Map.md "Map packs") | Map baker |
| `Source/DeadIron/Sim/Foliage/`, `Source/DeadIron/Map/DIFoliage*`, `SimTest/Foliage/`, `Tools/map/make_trees.py`, `make_foliage.py`, `foliage_land.py`, `ue_foliage.py`, `Data/Maps/Estate/Trees/`, `Data/Maps/Estate/Foliage/` | The estate's trees and ground plants: where they grow, the plain C++ that reads them, the actors that draw them (Docs/Foliage.md) | Trees and plants |
| `Source/DeadIron/Sim/Workshop/` | Taking trucks apart (Dead Iron's parts register rules), and blasting, priming and painting parts (Torque Shed's paint job and spray coverage), plain C++ | Teardown and paint |
| `Source/DeadIron/Workshop/`, `Tools/ue_build_workshop.py`, `Data/Sounds/Workshop/` | The Unreal side of the workshop: teardown on each truck, loose parts, the tools, spray and blast jobs, their materials and sounds (Docs/Workshop.md) | Teardown and paint |
| `Source/DeadIron/Sim/Jet/`, `Source/DeadIron/Jet/`, `SimTest/Jet/`, `Tools/jet/` | The jets out of the sandblaster, the spray guns, the oil can and the pressure washer, as particles (grit and dust, droplets and mist, water). Their materials stay at `/Game/Rooms` (built by `Tools/jet/ue_jet.py`). The blast and paint rooms that first had them went on 1 Dec 2026 (blasting and painting anywhere in the shed: Docs/Workshop.md) | Rework blasting and painting like the clip |
| `Source/DeadIron/Fx/DIAuthoredFx.*`, `Source/DeadIron/Fx/DIWorkFxCheck.*`, `Content/Authored/Niagara/`, `Tools/workfx_test.ps1` | The workshop effects as hand-authored Niagara systems (blast, paint, oil can, welding, leak drips and puddles, wheel water): their contracts (the user parameters the game sets), loading with no fallback, and the on-screen check (Docs/WorkshopFx.md) | Rebuild workshop effects in Niagara |
| `Source/DeadIron/Sim/Recovery/`, `Data/Sim/Recovery/`, `Tools/recovery_sim/` | Recovery, plain C++: the winch, hook and cable, towing, the kinetic rope, the strap and block, planks and the shovel, the three recovery jobs' trucks (Docs/Recovery.md). The truck sim's `IBoards` and `IWinch` hooks (`Sim/Vehicle/Ground.h`, `Truck.h`) are shared with the truck sim | Recovery |
| `Source/DeadIron/Recovery/`, `Tools/ue_build_proving.py`, `Tools/recovery_coop_test.ps1`, `Data/Maps/Proving/`, `Data/Recovery/` | The Unreal side of recovery: the cable, the hook in hand, the control box, the kit in the world (Chaos), the proving ground and the jobs (on the proving ground and on the estate) | Recovery |
| `Source/DeadIron/Physics/`, `Source/DeadIron/Sim/Physics/`, `SimTest/Physics/`, `Data/Physics/`, `Tools/physics/`, `Docs/Physics.md` | Loose things as Chaos bodies (materials, weights), Chaos ropes and cables (`UDIRopeComponent`), hung loads, cloth and breakage (Docs/Physics.md) | Physics (cargo, ropes and canvas) |
| `Source/DeadIron/Sim/Hoist/`, `SimTest/Hoist/`, `Source/DeadIron/Hoist/`, `Tools/hoist_test.ps1`, `Docs/Hoist.md` | The shed's overhead hoist: trolley, chain and hook (plain C++), lifting engines and trucks by bumper or sling through the truck sim's pulls, its radio remote and wall cradle, the hands-off hoist check (Docs/Hoist.md) | Hoist |
| `Source/DeadIron/Sim/Lie/`, `Source/DeadIron/Lie/`, `SimTest/Lie/`, `Tools/lie_test.ps1`, `Docs/Lie.md` | Lying on your back on the floor and the mechanic's creeper to roll about on under a truck (Docs/Lie.md); the character's lying state lives in `Game/DICharacter` | Lying down and creeper |
| `Source/DeadIron/Sim/Push/`, `Source/DeadIron/Push/`, `SimTest/Push/`, `Tools/push_test.ps1`, `Docs/Push.md` | Pushing a vehicle by hand (the Push key, one person for a small vehicle and two for a big one, the lean); the pushing pace lives in `Game/DICharacter` (SetPushPace), the lean in `Sim/Avatar` (PushLean) | Let players push vehicles |
| `Source/DeadIron/Sim/Diagnosis/`, `Source/DeadIron/Diagnosis/`, `SimTest/Diagnosis/`, `Data/Diagnosis/core.json`, `Tools/diagnosis/`, `Data/Help/Topics/board.md`, `Data/Help/Topics/board-charts.md` (generated) | The fault-finding board: the charts' format and core chart, a job card's logic, the test bench and its observers, the solver; the whiteboard on the shed wall with its bay drop-down, the clipboard, tests that fill the card in (Docs/Diagnosis.md "The fault-finding board"). Each fault area owns its own `Data/Diagnosis/<area>.json` and `Sim/Diagnosis/Observe<Area>.cpp` | Fault-finding board |
| `Source/DeadIron/Sim/Fix/`, `Data/Fix/` | Find, fix and start: Dead Iron's fault list and starting conditions, what hands and tools do to her batteries, fuel, oil and water, and what can be read off her (dials, meter, dipstick, smoke), plain C++ (Docs/Fix.md) | Find, fix and start |
| `Source/DeadIron/Fix/`, `Tools/ue_build_fix.py`, `Tools/fix_test.ps1`, `Tools/fix/` | The Unreal side of fixing: her service points, the diagnostic tools, the bench's things, the cab's dials, the stack's smoke and the engine's sound | Find, fix and start |
| `Source/DeadIron/Sim/Exhaust/`, `Source/DeadIron/Exhaust/`, `SimTest/Exhaust/`, `Data/Exhaust/`, `Tools/ue_build_exhaust.py`, `Tools/exhaust_test.ps1` | Exhaust smoke, radiator steam and heat haze: their colour and thickness from the engine (black for the big and old, grey for the newer and cold starts, blue for burning oil), the plume's puffs and its volumetric body, the haze when she runs hot (Docs/Exhaust.md). Fed by `Fix/DIFixComponent` | Exhaust |
| `Source/DeadIron/Sim/Leak/`, `Source/DeadIron/Leak/`, `SimTest/Leak/`, `Data/Leaks/`, `Tools/leak_test.ps1` | Leaks you can see: drips at the sim's own leak rates (oil, coolant, the fuel filter's drain tap) and the puddles they make, grown, dried, saved and sent to every machine; `UDILeakSubsystem::HostSpill` for anything else spilt (Docs/Leaks.md) | Show oil and water leaks |
| `Source/DeadIron/Sim/Vehicle/OilLeaks.h`, `Source/DeadIron/Sim/Leak/OilRuns.*`, `Source/DeadIron/Leak/DIOilLook.*`, `Source/DeadIron/Leak/DIOilHands.*`, `Tools/oil/`, `Tools/oil_test.ps1`, `Tools/vehicles/blender/engine_split.py`, `Data/Leaks/oil_sources.json`, `Data/Vehicles/<kind>/source/engine.glb`, `SimTest/Leak/oil_leak_test.cpp`, `Data/Diagnosis/leaks.json`, `Source/DeadIron/Sim/Diagnosis/ObserveLeaks.*`, `Docs/OilLeaks.md`, `Data/Help/Topics/diagnose-oil-leaks.md` | Oil leaks you can trace (fault-finding board D3L): every engine split in Blender into block, head, rocker cover, sump, oil filter and rear seal; six leaks by their own rules; their oil runs down her pieces, fresh then grime, wiped by the rag and degreaser; their charts (Docs/OilLeaks.md) | Oil leaks you can trace |
| `Source/DeadIron/Sim/Kit/`, `Source/DeadIron/Kit/`, `Data/Kit/` | What a player holds, packs and carries: the hot bar, the backpack, things in the hands and lying about (Docs/Kit.md). Other areas add their own rows to `Data/Kit/items.json` | Find, fix and start |
| `Source/DeadIron/Weather/`, `Source/DeadIron/Sim/Weather/`, `SimTest/Weather/`, `Tools/ue_build_weather.py`, `Tools/weather/`, `Data/Sky/` | Day, night and weather: Dead Iron's weather and wet ground, torque-shed-ue's sky, the replicated weather actor, the rain, `MPC_Weather` (Docs/Weather.md) | Weather |
| `Source/DeadIron/Sim/Water/`, `Source/DeadIron/Water/`, `SimTest/Water/`, `Tools/water/`, `Tools/water_test.ps1`, `Data/Water/` | Water: the water contract (`IWater`: surface, depth and current at a point), the estate's burns, lochs and sea and their floods, the water reacting to trucks and players (ripples, bow waves, wakes), spray, splashes and water sounds (Docs/Water.md) | Water |
| `Source/DeadIron/Sim/Wet/`, `Source/DeadIron/Wet/`, `SimTest/Wet/`, `Tools/wet/` | Water's marks and water that changes: the wet line, washing and caked mud on the trucks, wet tyre tracks, puddles in ruts, the burns' spate and the fords' danger (Docs/Wet.md) | Wetness |
| `Source/DeadIron/Sim/Mud/`, `Source/DeadIron/Mud/`, `SimTest/Mud/`, `Tools/mud/`, `Tools/ue_build_mud.py`, `Data/Mud/` | Mud the tyres pick up and fling (globs and spray, along the tread), and the mud coat it builds where it strikes the trucks (Docs/Mud.md) | Mud |
| `Source/DeadIron/Sim/Vehicle/Cab.*`, `Data/Vehicles/cabs.json`, `SimTest/Cab/` | The cab view: each kind's driver's eye and cab controls (dumped from Dead Iron by `Tools/fix/dump_works.ts`), clicking them from the seat (`ADITruck::ApplyView`, `CabFrame`) (Docs/CabView.md) | Cab view |
| `Source/DeadIron/Help/`, `Source/DeadIron/Sim/Help/`, `SimTest/Help/`, `Data/Help/` (except each area's own topic files), `Tools/help/`, `.github/workflows/help.yml` | The in-game help on F1: the screen, the topic format, search, the pictures and their capture, the check that every key and feature has a topic (Docs/Help.md). **Every area writes and keeps its own topics in `Data/Help/Topics/`** | Help |
| `Tools/shed/`, `Data/Shed/`, `Source/DeadIron/Props/`, `Source/DeadIron/Shed/`, `Source/DeadIron/Sim/Shed/`, `SimTest/Shed/`, `.github/workflows/shed.yml` | The sheds the players start in (a lonely shed: an empty yard, three walls), the noticeboard where they order the vehicle they start in (Docs/Shed.md "The noticeboard"), fitted out with real props (torque-shed-ue's, Poly Haven scans, our own frame and hoist), the barn's real surfaces, and the packaged game's check that nothing ships as a placeholder (`-DIPropCheck`, `Tools/shed/props_test.ps1`) (Docs/Shed.md) | Shed |
| `Source/DeadIron/Sim/Upgrades/`, `Source/DeadIron/Upgrades/`, `Data/Upgrades/`, `SimTest/Upgrades/`, `Tools/upgrades/` | The shed upgrades: 40 to buy from the team's money at the noticeboard's Upgrades page, their props in the shed (hidden until bought, merged into the shed's layout from `Data/Upgrades/layout_upgrades.json`), what each does, saved (Docs/Upgrades.md) | Shed upgrades |
| `Source/DeadIron/Sim/Contracts/`, `Source/DeadIron/Contracts/`, `Data/Contracts/`, `SimTest/Contracts/`, `Tools/contract_test.ps1`, `Source/DeadIron/Shed/DIBoardPages.*` | Contracts: paid work for the team (cards on the shed's noticeboard with two clocks, pay, the one purse, reputation and tiers), the board's prices for vehicles, and the noticeboard's pages that other areas add theirs to (Docs/Contracts.md). The CB, the job director, upgrades and the shop post offers and spend through `UDIContractSubsystem` | Contracts |
| `Tools/lights/`, `Data/Lights/`, `Source/DeadIron/Lights/`, `Source/DeadIron/Sim/Lights/`, `SimTest/Lights/`, `.github/workflows/lights.yml` | The portable work lights in the shed: a tripod flood, a wheeled flood and an under-vehicle light, made in Blender, pushed about, slid under a truck, tilted and switched on and off; their 60 fps budget and hands-off check (`-DIWorkLightTest`, `Tools/lights/worklight_test.ps1`) (Docs/Lights.md) | Work lights |
| `VERSION`, `CHANGELOG.md`, `Tools/release/` | The version number, the list of builds, and the PC's packaging script that names the exe by version (Docs/Releases.md) | Releases |
| `Source/DeadIron/Sim/Pad/`, `Source/DeadIron/Pad/`, `SimTest/Pad/` | The controller: Dead Iron's button layout as a table, its stick and trigger shaping, the sticks and triggers in play (Docs/Controller.md). The buttons' bindings are the front end's `FDIKeys` | Controller |
| `Source/DeadIron/UI/DIMenus.*`, `Source/DeadIron/Game/DIKeys.*`, `DISettings.*`, `DISaveGames.*`, `Source/DeadIron/Sim/Front/`, `SimTest/Front/`, `Tools/menu_test.ps1` | The front end, after Torque Shed UE's: the title and Esc menus, Settings (graphics, sound, gameplay time and weather, controller and key bindings, profile), saved games (Docs/Menus.md). Other areas read keys through `FDIKeys` and add to a save through `UDISaveGames::RegisterSection` | Front end |
| `Source/DeadIron/Sim/VehicleLook/`, `SimTest/VehicleLook/`, `Tools/vehicle_look/`, `Tools/ue_build_vehicle_materials.py` | The trucks' looks: the bare surfaces' procedural materials (steel, brass, rubber, canvas, wood, glass, lenses) and the tyre squash from pressure and load (Docs/VehicleLook.md). ADITruck draws the squash | Vehicle looks |
| `Tools/surfaces/`, `Data/Surfaces/`, `Docs/Surfaces.md` | The vehicle surface library for the rebuilt trucks: tileable PBR sets (paint, primer, steel, rust, weld, grime, mud, rubber, wood, canvas, glass), the New to Wreck ageing recipe (compose.py, age.hlsl), M_DISurface, Blender previews (Docs/Surfaces.md) | Vehicle surface library |
| `Source/DeadIron/Game/DISpawnTest.*`, `Tools/spawn_test.ps1`, `Source/DeadIron/Game/DIStartTest.*`, `Tools/start_test.ps1`, `Tools/stand_test.ps1`, `Docs/Spawn.md` | Where the player and the truck start (the truck bay, the starts in the shed), the spawn check and the start-and-drive check (Docs/Spawn.md) | Spawn |
| `Source/DeadIron/Sim/Ambience/`, `Source/DeadIron/Ambience/`, `SimTest/Ambience/`, `Tools/sound_test.ps1`, `Docs/Sound.md` | The world's own sound (wind, trees, rain, birds, computed as Dead Iron's) and the packaged game's sound check (`-DISoundCheck`, run by `Tools/release/package.ps1`) | Sound |
| `Source/DeadIron/Sim/TruckSound/`, `Source/DeadIron/TruckSound/`, `SimTest/TruckSound/`, `Source/DeadIron/Game/DISoundReach.*`, `Tools/sound/`, `.github/workflows/sound.yml` | Every sound of a truck beyond her recorded engine, as Dead Iron computes them: her exhaust's pipes, the engine bay's layers and one-offs, the horn, the tools' sounds, and the ground, springs and body under her with the recorded creaks and hits (Docs/Sound.md "Every sound of Dead Iron"); how far every placed sound carries, and its check ("How far sounds carry"). Fed by `Fix/DIFixComponent` | Sound |
| `Source/DeadIron/Sim/Condition/`, `Source/DeadIron/Condition/`, `SimTest/Condition/`, `Tools/vehicle_look/rust.hlsl`, `Docs/Condition.md` | Each part's condition: Dead Iron's rust field, rust-through, dents from knocks and an old wreck's years, chipped paint that rusts (Docs/Condition.md) | Rust, dents and holes |
| `Source/DeadIron/Sim/Repair/`, `Source/DeadIron/Repair/`, `SimTest/Repair/`, `Tools/repair_test.ps1`, `Docs/Repair.md` | Dent and bend repair: the body hammer tapping dents out in rhythm, bends pulled straight by the winch, jack and bench press, her track rod pulling her steering, what a straight part is worth, the hands-off repair check (Docs/Repair.md) | Dent and bend repair |
| `Source/DeadIron/Sim/Director/`, `Source/DeadIron/Sim/Radio/`, `Source/DeadIron/Sim/Chart/`, `Source/DeadIron/Director/`, `Source/DeadIron/Radio/`, `Source/DeadIron/Chart/`, `Data/Director/`, `Data/Radio/`, `Tools/radio/`, `SimTest/Director/`, `SimTest/Radio/` | The job director (places found from the estate's ground, contracts dealt to them from the game's seed: board cards, CB call-ins and chance encounters), the CB radio's call-ins (bearing, distance and landmarks as a wedge, call backs, cross-bearings from a cab), and the paper map and compass they are plotted on (Docs/Director.md) | CB radio and job director |
| `Source/DeadIron/Sim/Shop/`, `Source/DeadIron/Shop/`, `Data/Shop/`, `SimTest/Shop/`, `Tools/shop/` | The Shed Shop: the catalogue of every vehicle's parts, kit and consumables with their prices, the parts book in the shed where they are looked at in 3D and ordered, deliveries (Docs/Shop.md). Spends from the contract core's purse | Shed Shop |
| `Source/DeadIron/Sim/Loop/`, `Source/DeadIron/Loop/`, `Data/Loop/`, `SimTest/Loop/`, `Tools/loop_test.ps1`, `Docs/Loop.md` | Closing the game loop (L0 to L5): a truck's history and its parts' tags, what a truck can do from its fitted kit, and the stages built on them (Docs/Loop.md) | Close the game loop |
| `Source/DeadIron/Sim/VehicleUpgrades/`, `Source/DeadIron/VehicleUpgrades/`, `SimTest/VehicleUpgrades/`, `Data/VehicleUpgrades/`, `Data/Vehicles/*/points.json`, the `upg_*` places and `parts/upg_*.glb` in each vehicle.json, `Tools/vehicle_upgrades/`, `Tools/vehicle_upgrades_test.ps1` | Vehicle upgrades: every kind's fitting points and allowance, the upgrades (real parts that bolt on and change a truck's own tuning while fitted), sold in the parts book's Vehicle upgrades chapter, fitted and removed by the workshop (Docs/VehicleUpgrades.md) | Vehicle upgrades |
| `Source/DeadIron/Sim/Prompts/`, `SimTest/Prompts/`, `Source/DeadIron/UI/DIInputDevice.*`, `Docs/Prompts.md` | The prompts for the device in use: tokens and keyboard names turned into the keys or pad buttons (Xbox, PlayStation) of whatever the player used last, the caps `UI/DIPrompts` draws (Docs/Prompts.md) | Prompts |
| `Source/DeadIron/UI/DILoadingScreen.*`, `Tools/load_test.ps1`, `Tools/release/pso_cache.ps1`, `Docs/Loading.md` | The loading splash: over each map load and Start Solo until streaming, PSOs, textures and the frame rate are ready; the bundled PSO cache; the first-minute fps check (Docs/Loading.md) | Loading |
| `Source/DeadIron/Sim/Dash/`, `Source/DeadIron/Dash/`, `SimTest/Dash/`, `Data/Dash/`, `Tools/dash/`, `Docs/Dash.md` | The cab's dials (faces, needles, warning lamps on every truck's dash) and the centred driving panel (gear, ratio, drive, diff, handbrake, the dials) (Docs/Dash.md) | Dash and HUD |
| `Source/DeadIron/Sim/Vehicle/RunningGear.*`, `Source/DeadIron/Sim/Fix/GearFaults.inl`, `GearDiagnosis.inl`, `SimTest/Fix/gear_faults_test.cpp`, `Tools/vehicles/running_parts.py`, `Tools/vehicles/blender/running_parts.py`, `Data/Vehicles/_running/`, `Docs/RunningGear.md`, `Data/Help/Topics/diagnose-{charging,clutch-gearbox,axles,brakes,steering}.md`, `Data/Diagnosis/running.json`, `Source/DeadIron/Sim/Diagnosis/ObserveRunning.cpp` | Running gear faults (fault-finding board D4): charging and lamps, clutch and gearbox, axles and shafts, brakes, steering and suspension, gear oil and brake fluid; their parts, models, tests and charts (Docs/RunningGear.md) | Running gear faults |
| `reference/dead-iron-64766a9/` | Untouched copy of Dead Iron at commit 64766a9. **Never edited.** | Nobody |
| `Docs/` | How things work; each owner keeps their own page | Each area its own page |
| `CREDITS.md` | Every third-party source and its licence | Everyone adds their own lines |
| `Tools/avatar/`, `Data/Avatar/`, `Docs/Avatar.md` | The player's body: the worker made in Blender from a script on the UE5 mannequin's bones, baked to one texture set, imported to `/Game/Avatar` | Player avatar |
| `Source/DeadIron/Sim/Avatar/`, `SimTest/Avatar/`, `Source/DeadIron/Avatar/` | The body's pose made in code (walk, crouch, look, hands to the wheel, levers and tools, seated in a cab), plain C++; its Unreal side (`DIAvatarComponent` on the character, `-DIAvatarTest`) | Player avatar |
| `Tools/manual/`, `Data/Manuals/`, `Source/DeadIron/Sim/Manuals/`, `Source/DeadIron/Manuals/`, `SimTest/Manuals/`, `Docs/Manuals.md`, `Data/Help/Topics/workshop-manuals.md`, `.github/workflows/manuals.yml`, the shed's `manual_shelf` and `manual_book` props | The workshop manuals: one book per vehicle made from its own parts, faults and pictures (Blender renders laid out as a book, then page pictures), the shelf of them in the shed, hover and click to read, the reader with its contents links and search (Docs/Manuals.md) | Workshop manuals |

Subfolders not listed belong to whoever adds them; add a row here in the same pull request.

## Plain C++ and SimTest

Anything under `Source/DeadIron/Sim/` is plain C++17 with no Unreal headers, so it builds in SimTest on
any machine (and in CI) as well as in the game. Each area adds its tests in its own folder,
`SimTest/<Area>/CMakeLists.txt`, which the top `SimTest/CMakeLists.txt` picks up by itself: nobody
needs to edit the top file. In an area's CMakeLists use the shared helper:

```cmake
di_sim_test(vehicle_test vehicle_test.cpp ${DI_SIM}/Vehicle/Truck.cpp)
```

It sets the warnings, the include paths (`SimTest/Harness`, `Source/DeadIron/Sim`, `Source/DeadIron`)
and registers the test with ctest, run from the repository root. `SimTest/Harness/simtest.h` has
`SIMTEST_CHECK`, `SIMTEST_NEAR` and `SimTest::Finish`. Test data goes in `SimTest/<Area>/data/`.

```
cmake -S SimTest -B build/simtest
cmake --build build/simtest --config Release
ctest --test-dir build/simtest -C Release --output-on-failure
```

## Branches and merging

- Branch from the latest `main`, named `<area>/<what>` (for example `net/upnp`, `vehicle/ranger-engine`).
- Small pull requests, merged as soon as they build: other threads build on `main`.
- Before merging: SimTest builds and passes (CI runs it on every pull request), and for Unreal code,
  the editor target compiles on the PC (Si-Beast) once it is available. Squash-merge.
- Never push to, branch from, or comment on the friend's `tartanski-cpu/Dead-Iron`. Copy only, into
  `reference/`, from the pinned commit.

## Unreal content

Nothing under `/Content` is tracked. Levels and assets are built on the PC by editor Python scripts in
`Tools/` from source data in `Data/` (as torque-shed-ue does), so the repository stays text and source
meshes. Bought (Fab) assets are imported locally and never committed.

## Targets every area keeps to

- **60 fps or better in gameplay** on the PC (RTX 4090 class), host and client.
- **No z-fighting.** No two surfaces coplanar where both can be seen: lift decals, road ribbons, puddles
  and ground patches at least 1 cm (more far from the camera) off what they sit on, or cut the surface
  under them; never stack two meshes' faces in one plane. The camera's near plane stays at 10 cm.
- **Multiplayer from the ground up.** A listen server: the host simulates every truck in one
  fixed-step loop; clients send what they do and draw the result. Players on foot use the
  character movement's own prediction.
- PC flat screen only (no VR).

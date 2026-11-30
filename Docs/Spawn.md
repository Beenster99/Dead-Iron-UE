# Where the player and the truck start, and righting a truck

Owner: the spawn thread ("Fix truck and player spawn"); the empty start and the noticeboard are the shed's
(Docs/Shed.md). Files: `Source/DeadIron/Game/DISpawnTest.*`,
`Source/DeadIron/Vehicle/DITruckRighting.*`, `Tools/spawn_test.ps1`, plus small parts of
`Game/DIGameMode.cpp`, `Net/DISession.cpp` (Start Solo), `Vehicle/DITruckSubsystem.cpp` (the truck bay),
`Vehicle/DITraceGround.cpp` (no roofs as ground), `Vehicle/DITruck.*` (IsOver, RightHer) and
`Tools/ue_build_yard.py` (starts and the bay).

## What a player gets

- Start Solo (or Host) puts you standing on the floor inside the shed, at one of the level's player starts.
  The title's camera start (tagged `Title`) is never used for a character: `ADIGameMode::ShouldSpawnAtStartSpot`
  refuses it once playing, and Start Solo clears the controller's old start spot. (0.1.0 dropped the
  player from the title camera's height, 9 m up.)
- An empty yard: a lonely shed, as in Dead Iron. The player walks up to the parts book beside the shed's noticeboard and orders
  the vehicle they start in (Docs/Shop.md "The Vehicles chapter"); it stands in the truck bay, drawn from her
  imported model, on her wheels. A level whose shed has no noticeboard yet (not dressed since) still gets
  the Ranger in the bay at the start, and so do the hands-off tests, all but the spawn check and the start
  check (`-DISpawnTest`, `-DIStartTest`), which order theirs at the board.
- **Backspace** near a truck on her side or roof (within 9 m), or in her seat, stands her back on her wheels
  (`ADITruck::RightHer`, host; `DeadIronSim::TruckSim::Right`). The prompt says so. Rebindable in
  Settings > Controller > Keys. The start's truck (the bay's, or the one placed near the start) rights herself if she goes over in her first 3 to 10 s; other trucks, such as a recovery job's, are left as placed.

## A level's contract

- **Player starts**: put them inside the shed, on the floor (capsule half-height 90 cm: the start's
  z = floor + 92). One tagged `Title` for the title menu's camera, anywhere.
- **The truck bay**: any actor tagged `DITruckBay` (the yard uses a TargetPoint). What the noticeboard
  orders stands there, her nose along its +X, on whatever is under it; with the bay taken, on the first
  clear place beside it, ahead or behind (`UDIShedSubsystem::HostOrder`). The old start truck, where there
  is one, stands there too; with no bay, on the first clear spot 6 to 25 m ahead of the first start.
- **The noticeboard**: a shed prop tagged `DINoticeboard`, placed by `Tools/shed/ue_shed.py` from
  `Data/Shed/layout.json`.
- The yard (`Tools/ue_build_yard.py`), and the estate's shed, which is the same barn (`Tools/map/ue_build_estate.py`, in the shed's frame): starts in two rows of four at x -1000 to -400, y 920 and 1120;
  the bay at (500, 1300, 5) facing -Y (south, out of the barn's open front). Keep clear: truck bay
  x 0 to 1050, y 820 to 1780; starts x -1100 to -350, y 820 to 1200; and the open south side.
- The truck's traced ground ignores anything more than 3 m above her middle (a roof, a beam), so she can
  stand under a roof.

## The automatic check

`-DISpawnTest` (packaged game or editor): starts at the title, presses Start Solo, follows travel to the
chosen map, checks `spawn:empty-yard` (no truck near the start) and `spawn:noticeboard` (a board within
30 m), orders the Ranger at the board 2 s in as a player would (`spawn:order`, `UDIShedSubsystem::HostOrder`),
watches 12 s, then logs `DI TEST PASS`/`FAILED` for `spawn:play`, `spawn:grounded` (started
within 30 cm of the floor, still on the ground), `spawn:in-shed` (a roof over the player),
`spawn:one-truck` (within 100 m of the player: the estate's recovery jobs stand their own trucks far off), `spawn:real-truck` (her model's parts drawn, not boxes), `spawn:upright` (never over),
and `DI TEST PASS spawn` when all pass. Then it quits.

```
powershell -ExecutionPolicy Bypass -File Tools\spawn_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-<version>\Windows\DeadIronUE-<version>.exe"
powershell -ExecutionPolicy Bypass -File Tools\spawn_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
```

It runs once per built map (Yard, and the Estate when built) and ends `SPAWN TEST: PASS` or `FAILED`.

## The start-and-drive check

`-DIStartTest` (`Game/DIStartTest.*`, `Tools/start_test.ps1`): what a new player does, with the real key
events of their own bindings. From the title it presses Start Solo, takes the truck by the start
(`ADIStartTest::OrderTruck`: the shed's noticeboard once that is in), checks she is found healthy (the
a truck stood with no condition asked for is sound), then on foot puts the trolley jack under her left
sill and pumps her up and lets her down (the jack in hand on screen, its model under her clear of the
tyres), stands at her door, checks the prompt says how to get in, presses Board, checks the cab's hint
says to turn the master switch on, presses Master, holds Starter until she runs, lets the handbrake off,
puts her in first and holds the throttle until she has gone 8 m. Each step logs `DI TEST PASS start:...`
with what the on-screen hints said; `DI TEST PASS start` when all pass. `Tools/release/package.ps1`
runs it on the Yard after packaging, and a release fails without it (0.2.0 shipped a truck nobody could
start: every game dealt a hidden fault, and nothing on screen said so).

```
powershell -ExecutionPolicy Bypass -File Tools\start_test.ps1 -Game "G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-<version>\Windows\DeadIronUE-<version>.exe"
powershell -ExecutionPolicy Bypass -File Tools\start_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
```

The same player does the axle stand check, `-DIStandTest` (`Tools/stand_test.ps1`, same arguments): up to
`start:jack-up`, then an axle stand fetched, wound, set under her front axle's left end and her let down onto
it (Docs/Gear.md "Axle stands"). It ends `DI TEST PASS stand` and `STAND TEST: PASS`.

# Vehicle rebuild: looks, pictures and the side-by-side game

The trucks are being rebuilt in Blender with real PBR surfaces (the plan doc and
`/mnt/project-files/vehicle-rebuild/brief.md` in the project). Until the person has seen a rebuilt truck
in the game and said yes, today's model stays the one everybody plays; the rebuild sits beside it.

## Where a rebuild lives

- Source: `Data/VehiclesRebuild/<kind>/` (the same `vehicle.json` schema and part ids as
  `Data/Vehicles/<kind>/`, with `parts/<partId>.glb`). `Data/Vehicles/<kind>/` is untouched until the swap.
- Meshes: `/Game/VehiclesRebuild/<Title>/SM_<Title>_<partId>` (cooked with the game, `Config/DefaultGame.ini`).

## A truck's look

`ADITruck::ModelLook` (replicated, set before she begins play):

- None: today's meshes from `/Game/Vehicles/<Title>/`.
- `rebuild`: the rebuild's meshes; for a part not rebuilt yet, today's stands in (the log names them:
  "the rebuilt look, N part meshes rebuilt; M not under /Game/VehiclesRebuild/... yet").

Her pivots, positions, sim, parts and fixings still come from `Data/Vehicles/<kind>/vehicle.json`, so the
rebuild must match them (the rebuild's own checks hold it to that).

Ways to ask for it:

- `UDITruckSubsystem::Spawn(Kind, At, Yaw, ADITruck::RebuildLook)`.
- `-DIRebuild=scout[,ranger|all]` on the host's command line: every truck of those kinds wears it (the
  packaged build's `Rebuilt trucks.bat`). Not a test run: the game plays as usual.
- `-DISideBySide=scout[,...]`: the game as usual, and 8 s after the shed's level opens the host stands each
  kind in every condition of the order sheet (New, Rough runner, Won't run, Wreck), in pairs, today's on
  the left of each pair and the rebuilt one on its right, in a row on open ground near the shed (the
  packaged build's `Side by side.bat`).

## The pictures

`Tools/capture/vehicle_shots.ps1 -Game <exe> -Kinds scout` runs the Estate with `-DIVehicleShots=scout`
(`Source/DeadIron/Vehicle/DIVehicleShots.h`). For today's model and the rebuild (if any of it is imported),
in every condition, in the truck bay and on open ground outside, it stands the truck as the board would (her
body at the condition's age) and takes the same 28 views each time (no `top` where the roof is too low over her):

- whole: `left`, `right`, `front`, `back`, `top`, `front-left`, `front-right`, `rear-left`, `rear-right`,
  `walk-up` (a man's eye, walking up to her);
- arm's length (70 cm off her surface): `close-left-cab`, `close-left-front`, `close-left-rear`, the same on
  the right, `close-front`, `close-front-corner`, `close-back`, `close-back-corner`, `close-roof`, `close-bonnet`;
- under her: `under-side`, `under-front`;
- her cab: `cab-dash` (from her seat), `cab-across`, `cab-door` (her door from her mate's seat), `cab-window`.

The light is the game's own, the same each time: `-Clock 13 -Weather dry` by default. The pictures land in
the game's `Saved\VehicleShots\<kind>\<old|rebuild>\<place>-<condition>-<view>.png`, with 1600-wide JPEGs and
today's-beside-rebuilt pictures under `ready\`. The script stops at once if the STOP file exists.

Each round goes to `/mnt/project-files/vehicle-rebuild/captures/<round>/` and into the plan doc. Passing
checks is not done: the person judges the pictures.

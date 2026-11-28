# Changelog

Every playable build of Dead Iron UE, newest first. Versions are `0.MINOR.PATCH` until the game is
finished enough to call 1.0 (how they're picked: [Docs/Releases.md](Docs/Releases.md)). Each build
also has a build number, counted up by every package on the PC, so two packages of the same version
can still be told apart. The player's side of this list is the F1 help's "What's new".

## 0.2.0 (28 November 2026)

- Water: trucks feel fords, burns and floods and the water feels them (ripples, bow wave, wake), with
  spray, splashes and the water's sounds; drowned engines, water in the fuel and damp starters to fix.
- Wet trucks, washing off mud, wet tyre tracks, puddles filling ruts, burns in spate.
- The box trailer: tow it and load kit in it.
- Front end: title and Esc menus, Settings, rebindable keys, saved games, Dead Iron's pad layout.
- A proper start: in the barn with an upright Ranger outside; L rights a rolled truck. The yard and
  estate barns fitted out with real models; a release fails if it ships a placeholder.
- Everything the code loads by path is cooked (the real truck, sky, ground, water and sounds).
- Real hand tools: the nine hot bar tools (spanner, screwdriver, trolley jack, multimeter, penetrating
  oil, foot pump, sandblaster, primer gun, spray gun) modelled in Blender with baked PBR materials and
  LODs, in your hand and lying in the world.
- The PC's fixes from packaging 0.1.0.

Build 2: commit 735bb25 plus the PC's local compile fixes, packaged on Si-Beast 28 November 2026 to
`G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.2.0\Windows\DeadIronUE-0.2.0.exe` (4.14 GB, cook 0 errors;
149 fps average, worst frame 8.9 ms in the launch check). Title: "Version 0.2.0 (build 2)".

Known issues:
- The box trailer is a grey box with cylinder wheels: its model wasn't imported on the PC, so the
  release's placeholder check failed on it (PROPS TEST: FAILED, 5 placeholders in each of Yard, Estate,
  Proving, all the trailer).
- The estate's ground is untextured blue-grey.
- One shed prop (the rusted wheel rim) is missing; the distant ferry hut and a tabletop prop have no
  materials.
- Automated tests: the water test fails (the Ranger drives backwards) and the recovery co-op test
  times out after the guest leaves. Spawn, fix and help-picture tests pass; the estate ran at 87.8 fps
  (worst frame 14.6 ms) at 1440p.

## 0.1.0 (28 November 2026)

The first playable build: the end of Stages 0 to 3, with recovery, the estate and the workshop
arriving early.

- First-person co-op (one player hosts, friends join by address, on the LAN or with the router opened).
- The Ranger truck: Dead Iron's truck sim, sounds and model, driven from the seat.
- Mud and ruts that remember where you drove.
- The estate: Saddell, Kintyre, 10 km square, with tracks, fords, bog, forests and moor plants.
- Day, night and weather.
- Find, fix and start: three starting faults, the bench, the hot bar and backpack.
- The workshop: taking trucks apart, the engine crane, sandblasting, priming and painting.
- Recovery: winch, hook and cable, towing and righting, planks, shovel, strap and block, kinetic rope,
  and three recovery jobs.
- In-game help on F1.

Build 1: commit 094afe6 plus the PC's local compile and cook fixes (landing in the repo), packaged
on Si-Beast 28 November 2026 to `G:\Dev\Dead-Iron-UE-Builds\DeadIronUE-0.1.0\Windows\DeadIronUE-0.1.0.exe`
(3.74 GB, 3,888 packages cooked, 0 errors; 186 fps average in the yard at 1080p).

Known issues:
- The engine's running sound (`/Game/Fix/Sounds/MS_Engine`) was never built, so she may run quietly.
- The F1 help's pictures haven't been taken yet ("picture to come").
- The title says "Build 1": "Version 0.1.0 (build 1)" arrives with the next build (PR #43 landed after it was compiled).

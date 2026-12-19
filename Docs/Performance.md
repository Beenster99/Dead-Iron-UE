# Performance

The release gate (Docs/Releases.md "The play check") asks for 4K Epic at the player's own settings with a 1% low of
40 fps or more and no frame over 100 ms, outdoors as well as in the shed. 0.20.2 (build 43) passed the shed (68 avg,
44 low) but not outdoors: drive 39 / 28, rain 31 / 28, night 34 / 32, and a 150-170 ms frame whenever a truck was
stood out mid-play (a new pull-out job). This page is how the frame is measured, one variable at a time, and what was
found and fixed.

## The sweep

`Tools/perf_sweep.ps1 -Game <exe>` (or `-Editor <UnrealEditor.exe> -Project <copy>\DeadIron.uproject`) runs the play
check with `-DIPlaySweep` and a CSV capture (`-csvGpuStats`). Before the drive, with the Ranger parked on the estate
track, her engine running and the view from her seat held still (Game/DIPlayTest, Game/DIPerfProbe):

1. **Census** (`DI PERF census ...`): actors and what ticks (by class), what is drawn (by kind, within 100 m, shadow
   casters, movable), meshes with and without Nanite and the triangles of those without (by owner), instanced
   meshes' instances (most first, Nanite or not), procedural meshes and their triangles (by owner), Niagara systems
   running, lamps and their shadows, dynamic material instances. Taken again after the shed and after the drive.
2. **Sweep** (`DI PERF try <label>: ... | vs base: ...`): each line of `Data/Perf/sweep.txt` (a console variable, a
   show flag, or the game paused) held 6 s (2 s settle, 4 s timed) and put back, against the unchanged picture timed
   every five tries. Each window has the frame's average, 1% low and worst, and each thread's time (GPU, game,
   render, RHI) and which one bounds the frame. Dynamic resolution is held off for the sweep (it would spend any
   saving on pixels). Nothing in the list ships; it shows what each part of the picture or the game costs.
3. **Spawns** (`DI PERF spawn <kind> (first|again)`): every truck kind stood 40 m ahead twice, the spawn call's own
   time and the worst of the 30 frames after it. Every spawn in the game also logs
   `stood a <kind> in X ms: made, begun (built: model, body; the rest)`.

Then the play check's shed, drive, rain and night as usual; every 10 s window and every part now also logs each
thread's time. `Tools/perf/csv_sweep.py` splits the CSV by try: the base's costliest GPU passes, then for each try
the passes, threads and draw counts that moved. `-Trace` adds an Insights trace (cpu, gpu, frame, bookmark,
loadtime, named events), for the game thread's own work and the spawn frames.

It needs the GPU to itself: book GPU-EXCLUSIVE and SCREEN in /mnt/project-files/pc/slots.md (about 12 minutes).

## Findings

Measured on Si-Beast (RTX 4090), editor `-game`, 4K Epic, from the Ranger parked on the estate track. Results and
region exports in `Docs/perf-runs/2026-12-19-sweep1..5/`.

### The picture (GPU bound outdoors)

- Sweep 2 (DLSS-RR, the player's settings, dynamic resolution held off): 30.2 ms a frame parked, GPU 26.2 ms.
  Drive 28.1 ms avg (1% low 15.4 fps), rain 28.2 / 14.3, night 29.3 / 12.1. Driving, the game thread's 22 ms is
  13.6 ms ReflexSleep (waiting on the GPU) and 5.2 ms WaitForTasks: the frame is the GPU's.
- One change at a time (GPU ms saved): static meshes off 6.2 (trucks, rocks, shed: 1.3-1.5M non-Nanite truck
  triangles), half resolution 4.7, DLSS's own pass 4.2 (ray reconstruction 3.3 of it), shadows off 3.3, sun held
  still 2.3 (and 7 ms off the 1% low: every 0.1 deg sun step redraws every virtual shadow page), clock stopped 2.1,
  Nanite tessellation off 1.8, clouds 1.7, MegaLights 1.7, volumetric fog 1.4, trees out of the ray scene 1.1.
- Fixed: the spate (FloodRise) switched World Position Offset on for all 46 ground tiles, redrawing their shadows
  every frame (+4.8 ms). Only tiles under a hole evaluate WPO now, Rigid, redrawn when the flood or hole moves
  (Map/DIShadowCache). Sweep 2 confirmed ShadowDepths stayed 4.6-5.0 ms in rain.

### Truck spawns (game thread)

- Sweep 3: a spawn held the game thread 50-200 ms and the frames after up to 0.8 s. DIConditionLook::Press (the
  dented twin) was 44-750 ms; DIPartShapes::ShapeOf read part .glb files on the game thread (205 ms, a kind's first).
- Fixed: the dent press runs on the thread pool (sweep 4: sixty's 748 ms to 24 ms on the game thread; the part
  stays drawn until its twin is ready). Part shapes are read ahead on the thread pool when a truck starts
  (sweep 5: colossus HostStart 1,063 to 124 ms); bolts are drawn once their part's shape is in. The wreck deal's
  condition shapes are read side by side (ParallelFor) and kept once a part.
- The vehicle mesh preload (UDITruckSubsystem::PreloadVehicles) waited on nothing in an editor run (the registry
  scan hadn't begun); it now waits for it. In the editor it takes 90-220 s for 1,948 meshes and opens files on the
  game thread, so editor first spawns still sync-load (LoadObject 0.6-0.9 s). The packaged game's loader runs off
  the game thread: judge it on a packaged build.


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

(Filled in from the first sweep.)

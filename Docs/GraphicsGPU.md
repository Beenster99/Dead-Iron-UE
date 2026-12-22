# 4K Epic GPU test on the Estate road

22 December 2026 · graphics integration branch · Dead Iron 0.22.0 base · RTX 4090 · UE 5.8 Development game mode

Use **Dead Iron - Full Game Graphics Trial** on the desktop. Close any previous instance before opening it. Select 3840 × 2160, Epic, DLSS Quality and leave Hold 60 off to keep resolution fixed. Use ray reconstruction and 200% draw distance to match the test. The change applies across vehicles and maps at these graphics settings. The Scout shortcut and packaged game are separate.

## Timed rides

The third-person KTM 1390 SA followed the Estate road for 70 seconds at about 40 mph, dry at 11 am. Measurements start at 5 seconds. Offscreen 4K output used DLSS Quality with ray reconstruction at 2562 × 1441 internally. Frame generation was requested. These figures use game frame deltas and exclude generated frames. They cannot measure display pacing.

| Run | Rendered FPS | 1% low | Mean GPU | 99th percentile frame | Worst frame | Over 16.67 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Before | 47.79 | 33.6 | 20.18 ms | 25.54 ms | 44.70 ms | 98.84% |
| Integrated | 52.67 | 32.51 | 18.25 ms | 24.36 ms | 74.56 ms | 97.63% |
| Repeat | 51.78 | 33.03 | 18.46 ms | 24.80 ms | 47.54 ms | 97.83% |

The 1% low uses the mean duration of the slowest 1% of frames. The local evidence is in Saved/KTM_Quality_20261222_113554, Saved/GPUFinal and Saved/KTM_Quality_20261222_122429. All timed runs exclude screenshot readback and GPU captures. The first integrated ride missed the 16.67 ms GPU budget even on its fastest sample. At 60.29 seconds the game thread registered 74.36 ms while the GPU registered 17.52 ms. The timing counters do not identify which game-thread operation stalled. Capture Unreal Insights CPU scopes and waits around this stretch before changing simulation or streaming. The 74.56 ms hitch did not recur within half a second of the same point (20.90 ms maximum). Both rides did show a 46–48 ms frame at 68.51 seconds near waypoint 297. Trace that repeatable hitch as well. Game-thread samples exceeded budget 4.70% and 5.26% of the time. GPU samples exceeded it throughout both timed segments.

## GPU experiments

Four separate ProfileGPU captures per configuration at 8, 27, 48 and 64 seconds identified the cost of DLSS reconstruction and upscaling (4.28 ms average), Nanite visibility (2.97 ms), base pass (2.43 ms) and shadow depths (1.75 ms) before changes. Passes overlap on different GPU queues. Adding those times would misrepresent the total.

| Diagnostic directory under Saved | Change | Mean GPU outside capture windows |
| --- | --- | ---: |
| GPUOriginal | Unchanged | 20.06 ms |
| GPUOptA | Four-pixel Nanite dicing and asynchronous shadow and Lumen card rasterisation | 18.96 ms |
| GPUOptB | A plus overlapping clouds, acceleration structure builds, depth pyramid, light grid and reflections | 18.16 ms |
| GPUOptC | B with directional receiver masks disabled | 18.16 ms |

For diagnostics, exclude the first six seconds and 1.25 seconds either side of each capture and screenshot. B was retained. Disabling receiver masks gave no additional average saving and higher p99 frame time. Settings revert to startup values outside the targeted profile.

Nanite still displaces terrain. Increasing the target edge size from two to four internal pixels trades some geometric precision for lower raster cost. Dry ruts remained visible. Check close-up snow, motion and indoor transitions before merging. No changes to lighting samples, wall colours, shadow resolution, Lumen hit lighting, ray reconstruction or draw distance. In the four 4K pairs at 5, 23, 45 and 61 seconds, mean 8-bit luma differed by about 0.1 or less after cropping 150 pixels at each side, 120 at the top and 270 at the bottom. The camera transforms differ slightly between rides. Still images cannot verify temporal stability.

## Repeat

After building DeadIronEditor, run `Tools/graphics/KTM.ps1 -Mode Quality` from PowerShell for timing. Add `-ProfileGPU -Shots` on a separate ride to capture pass timings and images. The script prints the output folder. Close other game and editor instances first.

## Terrain and foliage hitch follow-up

The earlier KTM rides had a 46.60–47.54 ms frame at 68.51 seconds. The RideTrace CPU trace showed a 47.95 ms frame including 19.35 ms in static mesh compilation during World Partition streaming and 17.49 ms in the asset registry. Both are game-thread costs. The game logged a wait on T_19_08. At 35 mph with the previous synchronous policy, RideSlow reproduced the wait at 76.99 seconds and waypoint 297 (44.07 ms). That distinguishes a location trigger from a timer.

The uncooked standalone game now lets distant meshes compile in the background while retaining Unreal's synchronous safeguard for collision near every pawn, scaled to 32 times the pawn's largest bounds extent. This can delay the first appearance of a distant mesh. It does not modify cooked builds or the editor's normal play mode. Asset registry settings remain unchanged. Nanite's rut update now reuses the centre of the padded texture sample and skips the hidden legacy patch's separate height upload. Switching to that patch requests a full refresh.

A separate 67.49 ms frame near waypoint 260 included 36.44 ms adding foliage instances plus 18.88 ms of end-physics waiting. Registering all the bodies together still produced a 63.14 ms frame there. Distant foliage now starts preparing collision 60 metres ahead of the existing range in batches of up to 96 bodies per foliage actor per frame. Collision can therefore become active earlier. When the normal proximity check finds a pawn within range, it finishes any remaining bodies immediately. This preserves the original required range. Teleports or very dense chunks can still cause synchronous work. No multiplayer or deliberate collision-impact tests were run.

### Validation

All 40 mph timed runs keep the same 4K Epic profile and measure seconds 5–70. The earlier screenshot and profiler passes are excluded. Local results are under Saved in the directories named below.

| Timed run | FPS | 1% low | Mean GPU | Worst frame | Max near waypoints 255–265 | Max 68–69 s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| GPUFinal (previous) | 52.67 | 32.51 | 18.25 ms | 74.56 ms | 74.56 ms | 46.60 ms |
| RideRut | 52.88 | 33.08 | 18.11 ms | 65.81 ms | 65.81 ms | 22.35 ms |
| RideStage | 49.92 | 25.32 | 18.98 ms | 88.77 ms | 22.62 ms | 22.53 ms |
| RideStage2 | 52.78 | 36.67 | 18.18 ms | 41.68 ms | 23.21 ms | 26.04 ms |
| RideStage3 | 52.65 | 26.68 | 18.08 ms | 63.44 ms | 22.78 ms | 37.48 ms |

RideStage had a separate render-thread spike at 55.95 seconds. GPU utilisation dropped to 67% in the nearby two-second telemetry sample. The cause is unresolved. The repeat had no frame above 50 ms. The third run had its largest spike at 27.65 s. At waypoint 297 itself the three maxima were 20.67, 26.04 and 20.05 ms. No final run logged the T_19_08 wait. Overall 1% lows were worse in two of the three rides. Keep this experimental until further testing isolates those stalls.

The 60 FPS target is still unmet. This follow-up leaves lighting, upscaling ratio, shadow quality and draw distance unchanged. Additional asynchronous scheduling, tile clearing, coarser Nanite geometry and forcing Ray Reconstruction preset E did not demonstrate a meaningful GPU saving in the trials. These exploratory runs included multiple changes, so they cannot isolate small differences. No generated frames are counted.

To reproduce the slower location check add `-DIKTMSlow` to the KTM profile launch and use `Editor.AsyncStaticMeshPlayInEditorMode 0` in ExecCmds to restore the original mesh wait. The slow check lasts 82 seconds. For Insights captures use `-trace=cpu,frame,bookmark,gpu,log -statnamedevents -tracefile=<absolute-file-path>` on a separate ride.

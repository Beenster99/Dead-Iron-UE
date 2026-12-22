# Phase 2 · packaged Win64 Shipping benchmark

22 December 2026 · 0.22.0 graphics integration · UE 5.8 · RTX 4090

Open **Dead Iron - Phase 2 Shipping Trial** on the desktop for normal play. The shortcut launches the packaged game directly with the 2048 MB ray-tracing geometry pool used by the integration trial. It uses a separate profile under `Saved/Phase2/Play`. Use 3840 × 2160, Epic, DLSS Quality, ray reconstruction, 200% draw distance and Fixed 60 off. The earlier Full Game Graphics Trial shortcut launches the development build.

## Results

| Ride | Rendered FPS | 1% low | GPU mean | Frame p99 | Worst frame | Frames over 16.67 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Earlier development repeat (RideStage2) | 52.78 | 36.67 | 18.18 ms | 24.13 ms | 41.68 ms | 98.0% |
| Shipping 135753 | 57.07 | 30.95 | 16.79 ms | 22.53 ms | 145.73 ms | 84.9% |
| Shipping 140140 | 57.03 | 46.06 | 16.92 ms | 20.56 ms | 29.30 ms | 88.6% |

The final executable also completed a validation ride (140728) with the expected settings and normal Nanite binning. Its 25.32 FPS is excluded from the table. Another 3D application was active, with 59% GPU usage remaining after exit and Windows GPU counters identifying PioneerGame. The first two rides used the initial Shipping executable. The final revision adds extra diagnostic checks and the standalone trial launcher option for the same geometry pool. See the monitored retest below. The runner now checks GPU usage before launch.

Both initial Shipping rides covered about 1.16 km during the measured 65 seconds. The first run spiked at 8.56 seconds and the repeat did not. A cold cache is possible, but the available counters cannot assign the cause. The repeat's sustained cost exceeds the 60 FPS budget even without that spike. The packaging comparison is between separate launches, not a measurement of editor overhead alone.

The automated route uses the KTM 1390 SA in third person at 40 mph on Estate, dry at 11 am. Each test runs offscreen for 70 seconds. Discard the first five seconds, calculate FPS from mean frame duration, and calculate the 1% low from the mean duration of the slowest 1% of frames. Frame generation is requested. Generated images, display pacing and input latency are outside these figures.

## Rendering checks

Each ride records its viewport and runtime console variables at the end of the run. Checks include 3840 × 2160, Epic groups, 66.7% DLSS Quality, dynamic resolution off, ray reconstruction, Lumen hardware tracing, hit lighting, virtual shadows and 2× view distance. The NVIDIA libraries were loaded. A separate screenshot run (135951) shows textured road, ruts, vegetation and clouds at all four checkpoints. The cook reported sampler overflow on two SM5 terrain materials. This test used DX12 SM6. The SM5 path remains unresolved.

An alternate Nanite shading bin size in an experimental binary produced a black dotted grid. The game's DarkWatch diagnostic also temporarily changed lighting while investigating it. Exclude the entire Schedule run from comparisons. The final executable contains no scheduling experiment. The standard binning mode and all lighting settings remain in place.

## Reproduction

From the integration worktree run `Tools/graphics/ShippingKTM.ps1` after staging. Add `-Shots` only for a separate visual check. Each run gets its own timestamped user directory under `Saved/Phase2`. Inspect `Saved/BikeSettings.txt`, `Saved/BikeRide.csv`, `modules.txt` and `gpu.csv` inside it. The CSV columns are elapsed seconds, frame ms, speed in m/s, game ms, render ms, GPU ms, road index, X and Y in cm, and steering error in degrees.

The build uses the Win64 Shipping game target with Estate and Baked cooked, staged with Pak and IoStore under `Saved/Phase2/Stage/Windows`. It is an internal test package. No release version or multiplayer build number was published.

## Idle GPU retest and renderer experiments

The original final Shipping executable passed the 170836 ride at 49.83 FPS after preflight samples of 16%, 13% and 7%. Background 3D load was present immediately after exit. Treat this result separately. For subsequent runs the only game code change was to record four extra runtime console variables when the benchmark exits. The updated executable is staged under the same shortcut. All experiment settings are isolated to individual test profiles.

At 4K Epic with DLSS Quality the two monitored standard rides averaged 56.14 and 57.73 rendered FPS. The fastest experiment averaged 57.98. No full one-second interval averaged 60 FPS in any of the seven monitored rides. The second standard run needed 17.32 ms per frame on average and 19.73 ms at the 99th percentile. Reaching 16.67 ms requires saving about 0.65 ms on average and 3.06 ms at that percentile. GPU time alone reached 18.83 ms at the 99th percentile.

| Start | Test | FPS | 1% low | Mean GPU ms | p99 frame ms | Worst ms | Over budget |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 171321 | Nanite material visibility | 55.96 | 44.96 | 17.10 | 21.31 | 25.73 | 94.3% |
| 171515 | Standard | 56.14 | 45.11 | 17.16 | 20.44 | 27.96 | 93.3% |
| 171707 | Enhanced DX12 barriers | 57.98 | 48.32 | 16.67 | 19.70 | 26.38 | 78.4% |
| 171858 | Nanite shadow raster on graphics queue | 57.15 | 48.18 | 16.92 | 20.01 | 23.94 | 87.6% |
| 172046 | Enhanced DX12 barriers | 57.02 | 48.31 | 16.98 | 19.92 | 22.14 | 91.1% |
| 172235 | Enhanced barriers and shadow queue change | 57.36 | 48.53 | 16.87 | 19.93 | 22.98 | 87.4% |
| 172423 | Standard | 57.73 | 48.43 | 16.76 | 19.73 | 23.11 | 82.0% |

Windows 3D engine samples were collected approximately every two seconds. Across samples where the game's summed 3D counters exceeded 50, median other 3D activity was zero on every run. The maximum was 2 on 171321 and zero on the rest. These counters are summed across engines and can miss brief bursts or activity on other queues. Visibility and the two DX12 settings did not produce a gain larger than the variation between standard runs, so normal gameplay retains the original settings.

The worst frame at waypoint 297 was 19.93 ms and 19.81 ms on the two standard rides. The prior 47 ms stall was absent there. The next material work worth measuring is in `Tools/map/ue_build_estate.py`. The terrain blends eight layers and uses smallest-mip samples for colour calibration. Testing precomputed layer calibration requires preserving the actual compressed mip values, wetness, colour and normal output. The current measurements do not establish the saving from such a change.

For repeatable comparisons use `Tools/graphics/ShippingKTM.ps1` with optional `-Experiment Visibility`, `Enhanced`, `Overlap` or `Combined`. Each experiment writes only a test-specific Engine.ini. The runner rejects mismatched overrides. Run `python Tools/graphics/shipping_report.py` to summarise the timing files. Inspect the individual preflight, engine samples and runtime settings before comparing. Diagnostic screenshot rides are excluded.

Separate standard diagnostic rides at 135951 and 172612 produced 3840×2160 images at 5, 23, 45 and 61 seconds. Excluding 120 pixels above, 270 below and 150 on each side, mean 8-bit luma changed by at most 0.12 levels after rounding. The 99th percentile matched at all four points. This checks overall exposure on this daytime route only.

## Estate terrain trial · 22 December 2026

Use **Dead Iron - Phase 2 Terrain Trial** on this PC for manual testing. It launches the separate DX12 SM6 Shipping package under `Saved/Phase2/Terrain/Stage` with its own `Terrain/Play` profile. The Phase 2 Shipping Trial shortcut still points to the original control.

For near and distant Estate ground, skip the three rotated hex samples when a layer has exactly zero weight. Compute UV derivatives before branching. Preserve the grass fallback for missing weights, the full blend for nonzero weights, and the existing colour calibration, roughness, wetness and lighting. The two materials each have 12 guarded nodes. The generator includes the change on future Estate builds. To upgrade existing unguarded assets, back up both Estate materials, run UnrealEditor-Cmd with `-run=PythonScript -script=<absolute path to Tools/graphics/ue_guard_terrain.py> -nullrhi -unattended` on the integration project once, then cook Estate+Baked and stage to the terrain directory. The commandlet rejects already guarded materials. The Baked material and rut patch function are unchanged. The old and new cooks both warn about SM5 sampler limits on M_EstateGround and M_BakedGround. Only DX12 SM6 was validated.

Same executable hash, settings and route as above. Run `Tools/graphics/ShippingKTM.ps1 -Terrain` for the candidate or omit `-Terrain` for the control. Use `-Shots` separately. Maximum sampled competing 3D activity was zero for all four timed rides.

| Start | Package | FPS | 1% low | Mean GPU ms | Frame p99 ms | Worst ms | Frames over budget | Seconds at 60+ |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 190636 | Control | 56.70 | 48.47 | 17.03 | 20.11 | 22.58 | 93.7% | 0/65 |
| 191245 | Terrain | 59.07 | 42.12 | 16.30 | 20.23 | 62.11 | 59.9% | 7/65 |
| 191439 | Terrain | 59.61 | 47.75 | 16.16 | 19.50 | 27.05 | 51.1% | 24/65 |
| 191621 | Control | 57.53 | 48.19 | 16.82 | 19.94 | 22.99 | 84.8% | 0/65 |

Mean rendered FPS improved by about 3.9%. For each elapsed second from 5 to 70, average the two per-run GPU means for each package. The terrain package saved time in 65/65 windows, averaging 0.69 ms. Route progress varies slightly between rides. Neither 1% low improved. At 37.371 seconds on the first terrain ride, game thread time was 61.48 ms and reported GPU time was 16.42 ms. This suggests a game thread stall. Its cause remains unconfirmed. Even on the repeat, GPU p99 was 18.16 ms, above the entire 16.67 ms frame budget. No locked 60.

Compared 4K diagnostic captures at 5, 23, 45 and 61 seconds from 172612 and 191802. The same cropped mean luma changed by less than 0.6 on a 0–255 scale. No obvious changes in terrain blending, ruts or lighting appeared in the comparison. These captures cover fair daytime only.

## Frame timing trial · 22 December 2026

Manual test on this PC via **Dead Iron - Phase 2 Frame Timing Trial**. Same packaged terrain content and lighting, separate `Saved/Phase2/Peaks/Play` profile. Settings and limitations from the 40 mph run above apply. These are offscreen engine frame times. Only dry daylight on the Estate route has been measured.

### CPU investigation

At waypoint 156 the 194658 control recorded a 35.88 ms frame. The previous world tick spent 35.19 ms between pre-actor and post-actor delegates. GC recorded zero on this frame. The earlier 62 ms stall was also at waypoint 156. This locates a recurring stall within the actor update interval. It does not identify a particular actor. Other runs passed it without a comparable stall.

A separate repeating pattern lined up with the wet track window advancing 32 m at once, including in dry weather where it populates pre-existing tread prints. The new cap is 16 cells per step at 25 cm per cell. A single-axis crossing now refreshes 16,384 cells instead of 131,072. Jumps still refresh the full entering area. The grid remains 256 m across. The window follows the camera more closely, so live marks near its outer boundary can expire at a slightly different point. For road segments beyond an endpoint, skip the hypotenuse calculation if either component already exceeds the accepted radius. The distance test for remaining candidates is unchanged.

`wet_test`, `puddle_test` and `worn_ways_test` passed in Release. The new test counts the entering cells through 32 m of travel, a negative crossing and a teleport.

On both 40 mph and the separate slower 35 mph ride (195227), the render thread exceeded 16.67 ms at waypoints 49, 94, 139, 184, 223 and 266. The second event moved from 23.0 s to 25.5 s. The six events are spaced about 144 m apart along world X. They persisted after the CPU change. Precise attribution needs render thread scopes or a trace of resource uploads and waits at these locations. The game thread probes measure wall time, not exclusive CPU usage. The outside interval includes frame pacing.

### Shipping comparisons

Use `Tools/graphics/ShippingKTM.ps1 -Peaks` for the updated build. Add `-Slow` for the spatial diagnostic only, or `-Experiment Hardware`, `Compute`, `Clear` or `Patches` for isolated overrides. Run `python Tools/graphics/ride_peaks.py` for the breakdown. The saved samples append before-actor, actor, after-actor, outside and overlapping GC times to the original ten columns, then where available visual foliage, collider build, removal, append, rut, ground cover and wet tracks in ms.

Hardware and Compute change the hardware raster threshold from 32 pixels to 12 and 64 respectively. Clear uses tile clearing. Patches changes the maximum patch group size from five to four. No experiment adjusts lighting, tessellation density or view distance.

| Run | Change | FPS | 1% low | GPU mean / p99 ms | Frame p99 / max ms | Game p99 / max ms | Crossing median ms | Over budget |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 194300 | Terrain Standard | 59.73 | 50.25 | 16.17 / 18.22 | 19.15 / 22.90 | 12.17 / 18.73 | 13.14 | 50.0% |
| 194658 | Original Standard | 59.37 | 48.28 | 16.24 / 18.39 | 19.53 / 35.88 | 12.37 / 35.17 | 12.66 | 54.9% |
| 194850 | Original Hardware | 60.04 | 46.93 | 16.04 / 17.98 | 19.41 / 43.93 | 14.23 / 22.67 | 16.23 | 45.6% |
| 195032 | Original Compute | 59.54 | 47.41 | 16.17 / 18.37 | 19.56 / 26.21 | 14.51 / 25.22 | 16.93 | 52.8% |
| 195424 | Original Hardware | 59.52 | 50.05 | 16.21 / 18.28 | 19.23 / 22.24 | 12.27 / 18.98 | 12.91 | 53.7% |
| 195605 | Original Standard | 60.04 | 50.66 | 16.07 / 18.15 | 19.14 / 21.17 | 12.02 / 17.67 | 12.89 | 45.2% |
| 195828 | Updated Standard | 59.37 | 49.78 | 16.26 / 18.26 | 19.29 / 21.86 | 10.24 / 14.27 | 7.64 | 57.2% |
| 200008 | Updated Clear | 59.31 | 49.76 | 16.29 / 18.24 | 19.34 / 21.45 | 10.26 / 19.75 | 7.87 | 58.8% |
| 200148 | Updated Patches | 59.99 | 49.62 | 16.08 / 18.24 | 19.11 / 23.03 | 10.28 / 16.32 | 8.41 | 44.8% |
| 200330 | Updated Standard | 59.39 | 49.95 | 16.26 / 18.29 | 19.22 / 22.38 | 10.54 / 19.49 | 7.87 | 57.6% |

Crossing median is the median of each waypoint's maximum game thread time at 42, 52, …, 182 on the straight section. Standard runs averaged 12.78 ms across those two medians before and 7.76 ms after, about 39% lower. These comparisons include the endpoint rejection and window changes together. The worst game thread event in 200330 was still at waypoint 156 (19.49 ms). On 200008 it took 19.75 ms, of which the wet track scope measured only 0.03 ms. The 35–62 ms outliers were absent on the updated runs, but a permanent resolution is unproven.

The updated standard runs averaged 59.38 FPS vs 59.71 across the two instrumented controls. No demonstrated full-frame improvement. GPU p99 was 18.26–18.29 ms after the changes, about 1.6 ms above budget even before other frame costs. No alternative renderer scheduling setting showed a reliable gain beyond run variation. The manual trial retains standard Nanite settings. The highest-priority follow-up is a detailed actor and render thread trace around the locations above and a GPU pass capture around 44–48 s. No generated frames counted.

The 200514 diagnostic passed with hardware Lumen hit lighting, virtual shadows and ray reconstruction. Compared with terrain diagnostic 191802 at 5, 23, 45 and 61 seconds, cropped mean 8-bit luma differed by less than 0.3 at every checkpoint. No obvious lighting or tread-detail regression was visible. Still images cannot verify temporal stability, and the route does not test heavy weather.

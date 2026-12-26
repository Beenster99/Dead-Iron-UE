# Phase 2 · packaged Win64 Shipping benchmark

22 December 2026 · 0.22.0 graphics integration · UE 5.8 · RTX 4090

[Graphics plan and remaining tests](GraphicsPlan.md)

For the latest standalone build open **Dead Iron - Phase 2 Render Trial** and use the settings in the final section. For the opt-in shadow experiment use **Dead Iron - Phase 2 Shadow Trial** on the desktop. **Dead Iron - Phase 2 Visibility Trial** retains the previous lighting behaviour. See the final section before comparing performance.

The original **Dead Iron - Phase 2 Shipping Trial** is an earlier baseline. The shortcut launches the packaged game directly with the 2048 MB ray-tracing geometry pool used by the integration trial. It uses a separate profile under `Saved/Phase2/Play`. Use 3840 × 2160, Epic, DLSS Quality, ray reconstruction, 200% draw distance and Fixed 60 off. The earlier Full Game Graphics Trial shortcut launches the development build.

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

The earlier terrain baseline uses **Dead Iron - Phase 2 Terrain Trial**. It launches the separate DX12 SM6 Shipping package under `Saved/Phase2/Terrain/Stage` with its own `Terrain/Play` profile. The Phase 2 Shipping Trial shortcut still points to the original control.

**Removed on 26 December 2026.** With this in M_EstateGround the packaged 0.23.0 hung the GPU in the Estate's first frames (NodeAndClusterCull, page fault) in about half of the start checks at 1280x720. A version with one branch and a single return hung too. Without it: no hang in 10. The rest of this section is the record of the trial; its script and `terrain_hex.py` are gone.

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

## 22 December 2026 � Unreal Insights and water updates

UE 5.8, 0.22.0 integration, RTX 4090. Third-person KTM 1390 at about 40 mph, dry 11 am Estate route. Each performance run uses offscreen packaged Shipping, seconds 5�70, 3840�2160 Epic, DLSS Quality with ray reconstruction, hardware Lumen hit lighting, virtual shadow maps, 200% draw distance and engine frames only. Frame generation is requested by the profile, with no generated frames counted. A lock requires every measured frame to meet 16.67 ms. Timing a dry ride alone cannot certify other conditions or display pacing.

### Attribution

Shipping compiles out the required trace channels. The staged Development diagnostics use the same cooked content index as Shipping. Compare by waypoint and one-second ride markers. Tracing adds overhead. Initial Development captures 211103 and 211343 used TSR despite the DLSS cvars. They are excluded from GPU comparisons. The diagnostic launcher now explicitly enables the plugins. Five ProfileGPU captures in GPU_20261222_211636 confirm DLSS-RR 2562�1441 to 3840�2160.

Trace_20261222_211843 showed a water quadtree update and water info custom passes at all six spikes. Render graph transient allocation rose to 2.14�3.42 ms against 0.34�0.46 ms in neighbouring frames. Visibility query waits also occurred on ordinary frames. Doubling buffered queries left six over-budget render frames. HZB occlusion produced 53. Switching the water info update from UE method 2 to method 1 retained zone dimensions and resolution and removed the repeated stalls in Shipping. The settings change follows the existing 4K Epic Quality profile and restores the prior method elsewhere.

Separately, the initial CPU capture showed DIWaterSound taking 29.12 ms at waypoint 156 during the first recorded sound load. Warming the existing cache at world start moves decode work into loading on non-dedicated worlds. Trace 211843 measured 0.525 ms maximum in this scope near 156. The different upscaler limits direct comparison.

### GPU at 44�48 seconds

Five separate ProfileGPU snapshots averaged 4.34 ms DLSS, 2.73 ms ShadowDepths, 2.48 ms Nanite visibility and 1.77 ms base pass. Async compute included 2.46 ms diffuse indirect and AO with 1.83 ms Lumen screen probes. Queues overlap and scopes nest. Do not sum them.

Across 210 graphics frames starting in [44,48) in trace 211843, ShadowDepths averaged 2.85 ms, p95 3.95 ms, peak 4.65 ms. Virtual shadow map rendering averaged 3.37 ms on the slowest ten vs 2.07 ms on the fastest ten. DLSS was 4.34 vs 4.26 ms. Inspect shadow page invalidation by moving primitives next. The dynamic shadow HZB experiment alone still had six stalls and GPU p99 of 18.05 ms, so shadow settings stay unchanged.

### Shipping results

Run IDs under Saved/Phase2/Shipping_20261222_*. Render thread maxima are within three waypoints either side of each crossing. Times in ms.

| Waypoint | Trace 211843 ride s | Shipping 212127 original method | Shipping 212706 method 1 override | Shipping 213141 integrated |
|---|---:|---:|---:|---:|
| 49 | 13.11 | 20.3 | 4.4 | 4.8 |
| 94 | 23.05 | 21.2 | 4.9 | 4.3 |
| 139 | 33.01 | 23.0 | 4.5 | 5.0 |
| 184 | 43.06 | 21.6 | 4.4 | 4.3 |
| 223 | 51.96 | 20.9 | 4.6 | 4.2 |
| 266 | 61.56 | 21.0 | 4.4 | 4.4 |

| Run | FPS | 1% low | GPU mean / p99 ms | Frame p99 ms | Frames over budget | RT over budget |
|---|---:|---:|---:|---:|---:|---:|
| 212127 audio warmed | 59.73 | 50.13 | 16.10 / 18.07 | 19.27 | 49.9% | 6 |
| 212706 method 1 override | 59.77 | 50.24 | 16.09 / 18.02 | 19.14 | 48.9% | 0 |
| 213141 integrated | 60.24 | 51.60 | 15.99 / 17.82 | 18.87 | 40.3% | 0 |

The repeated render-thread spikes are resolved on both rides. Overall FPS gains are within run variation. Worst frame in 213141 was 21.50 ms at 32.30 s. GPU p99 still exceeds the entire frame budget by 1.15 ms. No locked 60.

### Follow-up trace and caveats

Trace_20261222_213509 retained all six quadtree updates. On those frames the custom pass and committed resource scopes disappeared. Transient allocation dropped to 0.55�1.28 ms. Instrumented Development still showed visibility waits and 20.7�21.8 ms local render-thread maxima, unlike the untraced Shipping result. DIWaterSound peaked at 0.373 ms around 156. Across another 210 graphics frames the shadow map spread repeated at 3.46 vs 1.91 ms, with DLSS at 4.23 ms in both groups. This supports prioritising virtual shadow maps without proving which objects are responsible.

The traced Development processes returned 777003 after log closure, including after an explicit trace stop. The DLSS traces both passed the ride, provided 70 markers and exported the relevant windows. Use them for attribution only. Development also logged an invalid ShaderMap for an unnamed material at startup. No link to the six stalls was established. The Shipping tests exited cleanly.

### Heavy rain and water check

Development Ford_20261222_213320 used method 1. The stream bed, surface detail, water height at 76 points, spray, sound and visible ripple checks passed. Maximum height error was 0.50 cm. Frames with ripples enabled vs disabled differed around the truck by 20.6% of pixels, compared with 5.9% background change. Heavy rain failed the performance threshold at 47.7 FPS, 38.2 FPS 1% low and a 400 ms worst frame. The ford test uses inverse p99 for its low and includes screenshot work during the crossing. It cannot serve as a clean Shipping benchmark. The original method 2 control Ford_20261222_213726 also failed at 47.6 FPS, 38.2 FPS 1% low and a 400 ms worst frame. Both water surface checks passed. The wet-minus-bare detail metric differed (8.13 vs 22.72). The original bare-bed capture was visibly softer in a native-resolution crop. The metric is sensitive to that difference, so the comparison does not establish identical rendering.

### Reproduction

Use the isolated integration worktree. Stage the updated Shipping executable under Saved/Phase2/Visibility/Stage and Development under Saved/Phase2/Insights/Stage with identical cooked content. Run each command separately, waiting until the GPU is free. Substitute the actual trace and GPU folder names. Python analysis uses NumPy.

```powershell
./Tools/graphics/ShippingKTM.ps1 -VisibilityTrial -Experiment Control
./Tools/graphics/ShippingKTM.ps1 -VisibilityTrial
python Tools/graphics/shipping_report.py
./Tools/graphics/ShippingKTM.ps1 -PeakGPU
python Tools/graphics/peak_gpu.py Saved/Phase2/GPU_20261222_211636/run.log
./Tools/graphics/ShippingKTM.ps1 -Insights
$ride='Trace_20261222_213509'
./Tools/graphics/ExportRide.ps1 -Ride $ride
./Tools/graphics/ExportRide.ps1 -Ride $ride -Windows
python Tools/graphics/ride_insights.py "Saved/Phase2/$ride"
```

Manual testing uses the desktop shortcut **Dead Iron - Phase 2 Visibility Trial**, with its own Visibility/Play user folder. Select 3840�2160 Epic, DLSS Quality, ray reconstruction and 200% distance. Leave Performance and Hold 60 off to engage the profile.

## 23 December 2026 — Directional shadow redraws

The existing game Epic tier overrides UE 5.8's directional shadow resolution bias of −1.5 with +1 in Data/Lights/quality.json. Both Shipping runs retained the game's +1, 4096 physical pages, 8 directional rays with 4 samples per ray, directional receiver masks, hardware Lumen hit lighting, ray reconstruction and the same 0.1° sun step. No shadow quality, lighting, terrain, foliage or material settings were lowered. This is Dead Iron's Epic preset. It differs from stock UE Epic.

### Why the spikes occur

UE 5.8 FVirtualShadowMapPerLightCacheEntry::Update marks the first frame after a direction change uncached and invalidates again on the transition back to cached rendering. The existing sun controller compared entire orientations, including rotation around the light ray. At high elevation that overstates the change in illumination direction. The update compares the actual light vectors and still tracks the existing celestial model, clock and step threshold. This can change the timing of shadow movement, including for moonlight. Use di.SunRayStep=0 to compare the old calculation.

The packaged Development diagnostic recorded r.Shadow.Virtual.AccumulateStats from 40 through 52 seconds. Full allocation means every requested page had to be allocated anew. No page pool overflow occurred.

| Run | Setting | Frames | Full allocations | Mean requested | Mean new | Mean clears | Mean static invalidations |
|---|---|---:|---:|---:|---:|---:|---:|
| 090910 | Original | 621 | 56 | 165.93 | 17.93 | 39.49 | 1.01 |
| 091311 | Original, complete pages | 623 | 58 | 164.23 | 17.87 | 39.81 | 1.07 |
| 091629 | Light direction | 621 | 46 | 165.47 | 15.05 | 34.83 | 1.01 |

All 23 logged direction changes in 091629 matched the first frame of a double allocation. Full allocations fell 17.9% and mean page clears fell 11.8%. The complete-page test reduced dynamic invalidations from 131 to 13 per frame but increased non-Nanite instances drawn from 121 to 172, with no clear timing gain. Receiver masks remain on. The initial runner rejected the complete-page log because UE printed false for 0. The log and saved settings confirmed the override and the comparison now accounts for Boolean formatting.

### Packaged Shipping results

UE 5.8 on RTX 4090, dry 11 am KTM ride in third person at about 40 mph. 3840×2160, DLSS Quality with ray reconstruction, 200% draw distance, no dynamic resolution. Seconds 5–70, engine frames only. Low FPS uses the average duration of the slowest 1%. All times in ms.

| Run | Sun | FPS | 1% low | Frame p99 | GPU mean / p99 | GPU 44–48 mean / p99 | Peak frame 37–40 | Over 16.67 ms |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 091815 | Original | 57.98 | 49.10 | 19.64 | 16.64 / 18.55 | 17.08 / 18.82 | 19.65 | 82.3% |
| 092006 | Ray | 57.67 | 45.91 | 20.00 | 16.67 / 18.67 | 17.15 / 19.50 | 33.98 | 86.6% |
| 092349 | Ray | 57.54 | 47.79 | 20.00 | 16.69 / 18.86 | 17.15 / 19.17 | 20.83 | 86.0% |
| 092533 | Original | 57.69 | 48.58 | 19.82 | 16.69 / 18.72 | 17.22 / 19.24 | 21.23 | 86.2% |
| 092823 | Ray | 57.42 | 47.47 | 19.97 | 16.76 / 18.67 | 17.26 / 19.43 | 20.34 | 87.3% |

The first four rides used the same executable and cooked content, in original / ray / ray / original order. Run averages were 57.84 vs 57.61 FPS, with mean 1% lows of 48.84 vs 46.85 FPS. The ray runs had isolated 33.98 ms and 30.43 ms frames at 38.45 and 35.27 seconds respectively. The GPU reported only 16.18 and 17.02 ms at those samples. The cause is unresolved. No reliable frame-time win and no 60 FPS lock. The final row checks the rebuilt opt-in configuration separately.

The integration branch keeps the original sun orientation check by default. The shadow benchmark and isolated Shadow Trial profile enable di.SunRayStep=1 through their own Engine.ini. The developer capture and complete-page control use the same cooked assets. Prioritise tracing the 35–39 second CPU/present timing and reducing sustained GPU work. Skipping the second VSM rebuild would risk using uninitialised static shadow data.

The 092202 screenshot ride is excluded from timing. Compared with the earlier 200514 integration captures at 5, 23, 45 and 61 seconds, the mean brightness of the centre band on 400-pixel previews differed by under 0.5 on a 0–255 scale. No obvious loss of shadows was visible. These stills cannot verify step visibility over time. Night, heavy rain and multiplayer remain untested with this change.

### Reproduction

Use the Shadow Trial staged Shipping build and the Insights Development stage with matching cooked content. The following commands run individually on the integration worktree.

```powershell
./Tools/graphics/ShippingKTM.ps1 -VSM -Experiment LegacySun
./Tools/graphics/ShippingKTM.ps1 -VSM -Experiment LegacyFull
./Tools/graphics/ShippingKTM.ps1 -VSM
python Tools/graphics/vsm_report.py Saved/Phase2/VSM_20261223_091629
./Tools/graphics/ShippingKTM.ps1 -ShadowTrial -Experiment LegacySun
./Tools/graphics/ShippingKTM.ps1 -ShadowTrial
python Tools/graphics/shipping_report.py
./Tools/graphics/ShippingKTM.ps1 -ShadowTrial -Shots
```

For manual testing open **Dead Iron - Phase 2 Shadow Trial**. Select 4K Epic with DLSS Quality, ray reconstruction, 200% distance, Performance and Fixed 60 off. This package uses its own Shadows/Play profile.

## 23 December 2026 — Nanite, Lumen and long frames

### Method

Integration only, packaged 0.22.0, UE 5.8, RTX 4090. Each timed run uses an isolated profile on the same dry third-person KTM route, 5–70 s at roughly 40 mph. 3840×2160 output at 66.7% DLSS Quality with ray reconstruction, Epic, hardware Lumen hit lighting, 200% view distance, dynamic resolution off, original sun movement, 4096 VSM pages, directional bias +1 as configured by the game, 8 rays × 4 samples. No reduction to lighting, shadow resolution, terrain displacement or draw distance. Engine frames only. The offscreen test cannot validate displayed frame generation or input latency. Each FPS low uses the slowest 1% of frames. All timing columns use milliseconds.

Runs 094401 through 094922 used the previous ground code with the new timers. The batched ground lookup starts at 095207. The final build also cleans up benchmark delegates and records allocation settings. Cooked content stayed identical. No screenshots in timed runs.

| Run | Setup | FPS | 1% low | GPU mean / p99 | Frame p99 / worst | Rut mean / p99 | Frames ≥30 ms | Over budget |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 094401 | Standard | 58.22 | 34.19 | 16.37 / 20.60 | 22.04 / 81.97 | 1.50 / 6.33 | 6 | 64.9% |
| 094553 | Static cull | 58.22 | 43.73 | 16.40 / 18.51 | 19.80 / 61.45 | 1.61 / 7.07 | 3 | 73.3% |
| 094737 | Async cards | 57.91 | 48.34 | 16.48 / 18.61 | 19.81 / 22.39 | 1.71 / 7.38 | 0 | 78.3% |
| 094922 | Sort tiles | 58.11 | 47.94 | 16.56 / 18.57 | 19.83 / 30.87 | 1.63 / 6.85 | 1 | 76.7% |
| 095207 | Standard | 58.63 | 41.41 | 16.35 / 19.04 | 20.02 / 92.80 | 1.25 / 4.42 | 2 | 65.1% |
| 095349 | Standard no polling | 58.38 | 34.02 | 16.36 / 18.23 | 22.58 / 59.83 | 1.48 / 5.25 | 14 | 68.6% |
| 095535 | Combined | 58.11 | 48.87 | 16.58 / 18.81 | 19.65 / 23.07 | 1.33 / 4.71 | 0 | 76.9% |
| 100122 | Scene buffers | 58.45 | 49.73 | 16.49 / 18.63 | 19.45 / 22.93 | 1.33 / 4.71 | 0 | 70.6% |
| 100305 | Nanite buffers | 58.79 | 48.00 | 16.37 / 18.34 | 19.58 / 38.25 | 1.39 / 5.21 | 1 | 64.5% |
| 100448 | Combined | 58.65 | 49.23 | 16.45 / 18.58 | 19.53 / 21.87 | 1.25 / 4.42 | 0 | 70.1% |
| 100630 | Standard | 59.13 | 50.26 | 16.35 / 18.28 | 19.32 / 20.85 | 1.23 / 4.51 | 0 | 61.9% |
| 100959 | Scene buffers | 58.36 | 48.53 | 16.54 / 18.75 | 19.68 / 34.21 | 1.26 / 4.34 | 1 | 72.7% |

### What stalled

The earlier 33.98 and 30.43 ms frames had 24.67 and 20.45 ms outside the world tick. Those captures lack stacks, so the exact cause of those two frames remains unknown. Further Shipping tests split outside time into world end to engine frame end, the gap, and the next frame start to world start. Timings on different threads overlap and may be reported one frame apart.

* 094401 at 48.05 s took 81.97 ms. World end to frame end occupied 77.16 ms, render-thread waiting 78.90 ms, GPU 16.47 ms.
* 094553 at 15.68 s took 33.02 ms with 29.52 ms in actor updates, including 11.78 ms foliage and 5.74 ms rut work.
* 094922 at 46.55 s took 30.87 ms with 30.15 ms GPU time. This peak differs from the long CPU waits.
* 095349 disabled periodic GPU queries and checked DLLs once before the measured interval. At 37.79 s it still took 59.83 ms, with 58.22 ms in actor updates. External 3D load was unmonitored. Polling cannot explain every stall.

Trace_20261223_095751 recorded all 70 ride markers. At 9.74 s the Development frame took 114.79 ms. The D3D12 submission thread spent 100.67 ms in CommitReservedResource while an occlusion query worker waited 104.83 ms and the game thread waited 96.42 ms at Sync_RenderingThread. The trace does not identify the resource or establish that the same call delayed the separate Shipping runs. At 26.74 s, 26.39 ms of a 30.27 ms frame was in actor updates. The trace process returned 777003 after closing the log. Its ride passed and the five windows exported, but only clean Shipping runs count for performance.

### Changes

In the same Development trace at 44–48 s, 210 graphics frames averaged 2.44 ms for Nanite visibility (3.50 ms peak). The async compute queue recorded 210 Lumen screen probe gathers averaging 3.46 ms (4.52 ms peak). Nanite card rasterisation averaged 0.20 ms. These scopes overlap other work. Do not add their durations to predict FPS. Virtual shadow maps still varied by 1.48 ms between the ten slowest and ten fastest graphics frames, compared with 0.23 ms for Nanite visibility.

The ground picture now obtains depth steps with its existing padded displacement sample. For a dug tile it reads the original depression separately from the berm. For untouched tracks it reuses the worn-way lookup. Tests compare the batched depths against individual DepthSteps and the displacement buffer against the old call on both dug and worn ground. All 183 ground checks and 6 road puddle checks passed.

Static cull uses Nanite's specialised static instance path. Async cards allows Nanite to capture Lumen surface cards asynchronously. Sort tiles orders radiance-cache trace tiles by direction. Combined enables all three. Scene buffers uses untiled instance storage and turns off reserved GPU Scene buffers. Nanite buffers separately tests ordinary Nanite streaming allocations.


### Decision

Keep the single-pass depth lookup. The monitored standard rides after the change took 1.25 and 1.23 ms on average in the rut scope, p99 4.42 and 4.51 ms, against 1.50 ms and 6.33 ms in the instrumented control. This scope covers more than the lookup itself. The two monitored standard rides were 58.63 and 59.13 FPS with very different worst frames. The later ride still missed 16.67 ms on 61.9% of frames. At 44–48 seconds its GPU mean was 16.81 ms and p99 was 18.92 ms.

Both combined runs avoided 30 ms frames, but their mean GPU costs were higher than both monitored standard runs with the same ground code. Standard 100630 finished with a better low and worst frame. Neither a reliable GPU saving nor a stall fix was established. Keep the normal allocator and all three renderer switches at their original settings. The two scene-buffer runs peaked at 13445 and 13378 MiB of total device memory, versus 13059 and 13006 MiB in the monitored revised standard runs. The second scene-buffer run still had a 34.21 ms frame with 31.16 ms of render-thread waiting. Avoiding those reserved resources alone did not eliminate stalls.

The 100811 standard and 101140 combined diagnostics captured 3840×2160 at 5, 23, 45 and 61 seconds. Compared with the earlier 092202 diagnostic and each other, no obvious change in road detail, lighting or shadows was visible. Still frames cannot verify temporal stability. Heavy rain and night were not benchmarked this pass. The Development log also repeated the pre-existing unnamed invalid ShaderMap warning. The log does not connect it to a particular material or hitch.

### Reproduction

The desktop shortcut **Dead Iron - Phase 2 Render Trial** opens the packaged Shipping executable and uses Saved/Phase2/Render/Play. Set 3840×2160, Epic, DLSS Quality, ray reconstruction, 200% draw distance, Fixed 60 off and Performance off. Use a third-person KTM ride at around 40 mph. The benchmark package under Render/Stage and the diagnostic package under Insights/Stage use the same cooked content.

```powershell
./Tools/graphics/ShippingKTM.ps1 -RenderTrial
./Tools/graphics/ShippingKTM.ps1 -RenderTrial -NoPolling
./Tools/graphics/ShippingKTM.ps1 -RenderTrial -Experiment CombinedGPU
./Tools/graphics/ShippingKTM.ps1 -RenderTrial -Shots
python Tools/graphics/render_report.py Saved/Phase2/Shipping_20261223_100630 --threshold 20
./Tools/graphics/ShippingKTM.ps1 -Insights
$ride='Trace_20261223_095751'
./Tools/graphics/ExportRide.ps1 -Ride $ride
./Tools/graphics/ExportRide.ps1 -Ride $ride -Stalls
```

Other RenderTrial experiments are StaticCull, Cards, SortTiles, SceneBuffers and NaniteBuffers. Substitute the new trace name for a fresh export. Use the five stall CSVs with stall_times.txt. Benchmark-only CSV columns 23–31 are frame tail, inter-frame gap, lead, game-thread wait, render-thread wait, RHI work, swap, game critical path and render critical path. Readback counters can lag. A zero swap counter in an offscreen run provides no information about on-screen presentation.

## 23 December 2026 — DX12 stalls and the texture budget

### Playable build

Use **Dead Iron - Phase 2 Render Trial** on the desktop. Choose 3840×2160, Epic with Epic textures, fixed DLSS Quality, 200% draw distance and Hold 60 off. Use third-person on the KTM at about 40 mph during a dry daytime ride to compare. The shortcut points to Render/Stage and keeps a separate Render/Play profile. This work stays on codex/graphics-integration.

On adapters reporting at least 20 GiB dedicated video memory, the 4K Epic fixed DLSS Quality preset now expands the stock 1000 MiB texture streaming budget to 2048 MiB. This is game-wide. The threshold is conservative and only the 4090 was tested. The change uses scalability priority after the quality refresh so explicit overrides take precedence and other presets can set their own budgets. No changes to lighting, shadow settings, material colours, DLSS mode or resolution. The allocator experiments remain opt-in.

### Shipping measurements

RTX 4090, D3D12 SM6, Estate. Each run used a separate user directory, the same cooked content, 70 seconds of riding, the first five seconds excluded, and no screenshots or Insights while timing. The numbers count offscreen engine frames. Frame generation was requested but the benchmark does not measure displayed frames or swap-chain pacing. Times in ms. VRAM is the highest sampled device-wide usage including other processes. Over budget means a frame exceeded 16.667 ms. The 1% low uses the mean duration of the slowest 1%.

| Run | Setup | FPS | 1% low | GPU mean / p99 | Frame p99 / worst | VRAM MiB | Frames ≥30 ms | Over budget |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 102338 | Stock 1000 MiB | 57.49 | 48.89 | 16.75 / 18.87 | 19.90 / 21.84 | 12963 | 0 | 78.7% |
| 102522 | 2 GiB | 57.41 | 49.38 | 16.80 / 18.84 | 19.64 / 23.29 | 13851 | 0 | 83.4% |
| 102705 | Primitive | 58.06 | 49.04 | 16.62 / 18.65 | 19.63 / 23.29 | 12993 | 0 | 73.8% |
| 102846 | Both | 56.96 | 48.41 | 16.91 / 19.17 | 19.84 / 22.41 | 13936 | 0 | 89.9% |
| 103104 | Automatic 2 GiB | 58.52 | 48.72 | 16.49 / 18.82 | 19.58 / 23.05 | 13761 | 0 | 69.8% |

The first four rides used one executable. Primitive disables reserved GPU Scene buffers with the stock texture budget. Tiled instance storage remains enabled independently. Both combines Primitive with 2048 MiB. The final run used the rebuilt executable with no overrides. Peak external 3D usage in sampled busy periods was at most 2%.

**The build did not sustain 60 FPS.** The automatic run met 60 FPS in one of 65 one-second windows. GPU time alone exceeded 16.67 ms on 35.4% of frames. At 44–48 s the median GPU time was 16.76 ms and p99 was 19.51 ms. The stock and forced 2 GiB rides differed by 0.08 FPS. The faster final result is within observed run-to-run variation. None of these rides reproduced the earlier large hitches. They cannot establish a hitch fix.

### Streaming and GPU scene memory

Development snapshots at one-second intervals are excluded from timing because RHI resource enumeration locks shared data. Memory_20261223_101938 exceeded 1000 MiB in 55 of 70 samples, peaking at 1614.62 MiB required. Memory_20261223_102151 needed at most 1604.79 MiB and stayed inside 2048 MiB throughout. Both reported zero wanting resources at sample times. The measured benefit is headroom for texture residency. These counters do not prove visible mip loss, disk stalls or exhaustion of the 24 GB card.

Both rides showed GPUScene.InstanceSceneData growing from 208 to 224 MiB at second 9 and GPUScene.PrimitiveData from 22 to 44 MiB at second 10. The Nanite cluster pool stayed at 592 MiB and the virtual shadow physical page pool at 512 MiB. Stable pool size does not exclude page traffic.

### DX12 timing

In Trace_20261223_095751, 120 reserved-resource commits started between markers 5 and 70. The longest took 100.675 ms near 9.61 s. In stall1.csv, 93.25 ms of that commit overlapped a gap between graphics scope boundaries for buffer uploads and GPUScene.Update. Compute had a similar 93.37 ms overlap. This is consistent with delayed submission. Scope boundaries alone cannot prove GPU idle time or identify which resource was committed. The last commit began near 25.73 s. On the same trace, the longest tracked resource-streaming update was 2.09 ms, virtual texture update 0.91 ms, Nanite streaming 0.64 ms and CreateCommittedResource 0.45 ms. Two earlier traces (211843 and 213509 on 22 December) peaked at 2.75 and 2.47 ms for reserved commits.

Trace_20261223_103435 with both experiments recorded 7 commits, maximum 2.018 ms, last at about 8.41 s. ResizeIfNeeded::MemcpyResource occurred 113 times compared with 15 in the earlier trace. This suggests a shift in work. The two traces changed both pool size and allocation mode, so they cannot isolate causality. Both Development traces completed 70 markers and logged Passed=1 but returned 777003 after log closure. Only clean Shipping runs count toward performance.

Keep the normal allocation path. A useful next capture would correlate a live displayed hitch with DX12 submission, queue activity and the exact allocation name. Separately, repeated GPU pass measurements around 44–48 s are needed to bring routine frames under budget.

### Visual check and reproduction

Compared Diagnostic_20261223_100811 with Diagnostic_20261223_103247 at 5, 23, 45 and 61 seconds. No obvious lighting or shadow regression in the paired stills. At 61 seconds a red vehicle was visible on the left only in the newer capture. Scene content can vary. These checks do not cover temporal flicker, heavy weather, night, or in-window presentation.

Run from the integration root with the matching Development and Shipping stages. Use the actual output folder names for new captures.

```powershell
./Tools/graphics/ShippingKTM.ps1 -Memory -Experiment Pool1G
./Tools/graphics/ShippingKTM.ps1 -Memory -Experiment Pool2G
./Tools/graphics/ShippingKTM.ps1 -RenderTrial
foreach ($test in 'Pool1G','Pool2G','Primitive','PoolPrimitive') {
    ./Tools/graphics/ShippingKTM.ps1 -RenderTrial -Experiment $test
}
./Tools/graphics/ShippingKTM.ps1 -RenderTrial -Shots
./Tools/graphics/ShippingKTM.ps1 -Insights -Experiment PoolPrimitive
$ride='Trace_20261223_103435'
./Tools/graphics/ExportRide.ps1 -Ride $ride
./Tools/graphics/ExportRide.ps1 -Ride $ride -Memory
python Tools/graphics/memory_report.py Saved/Phase2/Memory_20261223_101938 Saved/Phase2/Memory_20261223_102151 "Saved/Phase2/$ride"
python Tools/graphics/shipping_report.py
```

Use ExportRide -Stalls as well to correlate long commits with GPU scope boundaries. Pool1G reproduces UE's 1000 MiB setting. Pool2G sets 2048 MiB. Only the standard run verifies automatic selection.

## 23 December 2026 — GPU submission at 44–48 seconds

### Test setup

UE 5.8 on G:, Dead Iron 0.22.0 graphics integration, RTX 4090. Dry Estate KTM third-person ride near 40 mph, 3840×2160 Epic, fixed DLSS Quality at 66.7%, hardware Lumen with hit lighting and ray reconstruction, virtual shadow maps, draw distance 200%, 2048 MiB streaming pool. No lighting or shadow settings were changed. Isolated offscreen Shipping profiles. Engine frames only, excluding the first 5 seconds of 70. Frame generation cannot be assessed from these timings. A lock requires every frame within 16.67 ms.

The initial run used the previous executable. The rebuilt Shipping executable also records the settings for each experiment. Batch groups translated command lists until a GPU submission. Translate raises the translation job target from 256 to 1024 commands. VertexRaster switches off the Nanite mesh shader hardware path. BatchVertex tests Batch and VertexRaster together. Each experiment uses a private Engine.ini for that run.

| Run | Mode | Ride FPS | 1% low | Ride frames late | 44–48 FPS | Window frame p99 ms | Window GPU mean / p99 ms | Window late |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 121815 | Initial | 59.71 | 51.53 | 50.1% | 57.12 | 19.93 | 16.93 / 19.20 | 90.4% |
| 122303 | Batch | 60.21 | 52.13 | 41.8% | 58.71 | 19.19 | 16.54 / 18.47 | 68.5% |
| 122446 | Translate | 59.54 | 51.19 | 55.0% | 57.91 | 19.11 | 16.74 / 19.02 | 85.3% |
| 122629 | VertexRaster | 60.35 | 52.22 | 39.2% | 58.83 | 18.63 | 16.48 / 18.40 | 71.9% |
| 122811 | Control | 59.29 | 51.32 | 59.5% | 57.90 | 19.04 | 16.72 / 18.62 | 85.3% |
| 123031 | BatchVertex | 59.66 | 51.44 | 52.6% | 58.23 | 19.18 | 16.66 / 18.69 | 80.7% |

**Decision.** No locked 60. The combined run peaked at 21.32 ms at 45.909 s, close to the initial peak at 45.935 s. Batch and VertexRaster individually exceeded 60 FPS on average but missed the deadline on most frames in the window. Single runs cannot establish a repeatable benefit. Keep the playable settings unchanged. No visual parity or input latency claims for the experimental paths. The next target is the changing Nanite shadow workload near waypoint 196. Correlate individual caster bounds and page invalidations there before changing cache behaviour. Heavy weather and night were outside this pass.

### What the traces show

Trace_20261223_122002 recorded 211 graphics frames starting between ride markers 44 and 48. The longest SubmissionQueue_Process took 1.320 ms across 13,197 calls. The 22,213 ExecuteCommandLists calls peaked at 1.008 ms. The 24 reserved-resource commits peaked at 1.111 ms. No comparable event to the earlier 100.675 ms stall at 9.61 s occurred here. There is no evidence that driver submission consistently blocked this section for multiple milliseconds at a time.

The render thread waited for visibility for 12.979 ms per frame on average. The longest overlapping GPU occlusion query wait per visibility wait averaged 12.861 ms. Trace_20261223_095751 showed 12.938 ms overlap in a 13.040 ms wait. The game thread also waited on rendering for 11.147 ms on average in the new trace. These spans overlap work on other threads and queues. Adding them together would overstate the potential saving.

On the graphics queue the ten slowest frames spent 3.492 ms in virtual shadow map rendering compared with 2.286 ms on the fastest ten. The earlier trace showed a 1.478 ms spread. The new trace showed smaller differences for Nanite visibility (0.197 ms), DLSS (0.216 ms) and base pass (0.044 ms). Lumen screen probes on the compute queue averaged 3.433 ms. Inclusive scopes can contain waits, and queue times overlap. Frame ranking shows association, not causality.

Both Development traces returned 777003 after closing their logs. The rides passed and timing exports completed. Use these traces for diagnosis only. The Shipping benchmarks exited successfully.

### Reproduction

Run from the integration worktree with matching staged builds. Use fresh folder names for new captures.

```powershell
foreach ($mode in 'Default','Batch','Translate','VertexRaster','BatchVertex') {
    ./Tools/graphics/ShippingKTM.ps1 -RenderTrial -Experiment $mode
}
./Tools/graphics/ShippingKTM.ps1 -Insights
$ride='Trace_20261223_122002'
./Tools/graphics/ExportRide.ps1 -Ride $ride
./Tools/graphics/ExportRide.ps1 -Ride $ride -Submission
python Tools/graphics/submission_report.py "Saved/Phase2/$ride" Saved/Phase2/Shipping_20261223_122811
```

## 23 December 2026 — Shadow casters and page invalidation near waypoint 196

**Scope.** UE 5.8 on RTX 4090. Estate, third-person KTM at roughly 40 mph in dry daylight, Epic 3840×2160, DLSS Quality with ray reconstruction, hardware Lumen, 200% view distance, 2048 MiB streaming budget. Sun orientation check 0 with the existing 0.1 degree step throughout. The VSM runner normally overrides this, so these runs explicitly specify LegacySun or LegacyFull. No shadow casters, resolution, ray counts or light movement were reduced.

### Caster scan

VSM_20261223_151804 used UE's non-Nanite overlap diagnostics at a deliberately low threshold of 4 for 44–48 seconds. The engine reported the KTM front hub (13), rider helmet (9), rider body (8) and KTM body (8). These values describe overlap across shadow levels. They are neither unique page counts nor GPU costs. UE limits the diagnostic slots and throttles repeat reports. The front hub had a 0.32 m bounds radius and the bike body 0.97 m. No evidence here warrants hiding parts or freezing their shadows.

At 45.9 s, 8,852 registered dynamic-shadow-capable components had bounds within 300 m, including 8,665 ground cover components. This is a broad inventory. It includes components that can be culled. Zero dirty flags at tick time do not rule out animation or later updates. The Nanite counters in the VSM CSV returned zero even though the earlier GPU traces show Nanite rendering. The report cannot assign Nanite redraw cost to individual grass meshes. The scan delayed some log prefixes. Its timings are excluded and sun alignment uses independent runs without the scan.

### Page results

UE 5.8 VirtualShadowMapPhysicalPageManagement.usf marks dynamic pages uncached when a receiver mask is active because such pages can be incomplete. Dynamic invalidations alone overstate object-driven redraws. The following means exclude full allocation frames.

| Development capture | Window | Samples | New pages | Static invalidations | Dynamic invalidations | Clears | Non-Nanite instances drawn |
|---|---|---:|---:|---:|---:|---:|---:|
| 151950 masked | 44–48 s | 190 | 3.9 | 1.2 | 144.3 | 22.1 | 148.0 |
| 152531 complete | 44–48 s | 193 | 3.3 | 1.2 | 14.0 | 20.8 | 181.1 |
| 151950 masked | Waypoint 196 | 11 | 4.4 | 0.2 | 142.7 | 21.3 | 173.6 |
| 152531 complete | Waypoint 196 | 12 | 2.4 | 0.1 | 9.6 | 13.8 | 151.0 |

The masked frame at 45.89822 s allocated 5 of 169 requested pages. The complete-page frame at 45.90131 s allocated 2 of 165. Across 40–52 s both captures had 29 sun turns, each matching the start of a pair of full allocations. Neither had page overflow. Both showed 18 full allocations between 44 and 48 s, averaging 248.5 and 249.7 clears on those frames. UE's VirtualShadowMapCacheManager.cpp invalidates during the transition back to cached rendering because static pages may be uninitialised. Keep this protection intact.

### Shipping results

Engine frames from 5–70 seconds, excluding all scans, screenshots and traces. Offscreen timings exclude displayed frame generation and presentation latency. The short waypoint samples span just a fraction of a second and timing varies with the sun phase.

| Run | Setup | Ride FPS | 1% low | 44–48 FPS | Waypoint 196 FPS | Ride frames late |
|---|---|---:|---:|---:|---:|---:|
| 152157 | Control | 59.16 | 48.31 | 58.44 | 59.02 | 61.2% |
| 152344 | VertexRaster | 59.91 | 51.26 | 57.82 | 57.90 | 48.3% |
| 152718 | Complete pages | 59.73 | 51.44 | 58.33 | 58.40 | 50.9% |

Column 32 of BikeRide.csv now records whether the sun turned in the preceding world tick. Across 154 turns on the control ride, the mean frame rose from 16.82 ms at offset +3 to 17.49 and 18.01 ms at +4 and +5. The corresponding GPU samples were 16.21, 16.96 and 17.40 ms. The 45.9306 s frame came five ticks after a turn. The worst frame of the wider window came 13 ticks after one. This is an association across the pipeline, not a direct measurement of GPU latency. Excluding +4/+5 samples still leaves 58.66 FPS at 44–48 s on the control, with 77.1% of remaining frames late.

**Decision.** No locked 60 FPS. Keep the existing shadow and Nanite settings. Both alternatives were slower at waypoint 196. The highest-value remaining measurement is GPU work by Nanite shadow draw and material on ordinary frames, ideally with the same camera and sun phase across repeats. This pass did not assess night, rain or temporal visual parity for experimental overrides.

### Reproduction

Run in the integration worktree with staged builds and substitute the new output directories. The caster scan and clean page captures are separate on purpose.

```powershell
./Tools/graphics/ShippingKTM.ps1 -VSM -Casters -Experiment LegacySun
./Tools/graphics/ShippingKTM.ps1 -VSM -Experiment LegacySun
./Tools/graphics/ShippingKTM.ps1 -VSM -Experiment LegacyFull
foreach ($mode in 'Default','VertexRaster','LegacyFull') {
    ./Tools/graphics/ShippingKTM.ps1 -RenderTrial -Experiment $mode
}
python Tools/graphics/caster_report.py Saved/Phase2/VSM_20261223_151804 Saved/Phase2/VSM_20261223_151950 Saved/Phase2/VSM_20261223_152531 Saved/Phase2/Shipping_20261223_152157 Saved/Phase2/Shipping_20261223_152344 Saved/Phase2/Shipping_20261223_152718
```

## 23 December 2026 — Nanite ground cover and masked grass

### What is drawn

At 45.9 s the prior 151804 caster scan included 8,665 ground-cover instanced static mesh components containing 55,702 instances. All had Nanite mesh data. The scan includes only candidates capable of casting dynamic shadows with component bounds within 300 m. Some can be culled and some contain distant plants. It excludes non-shadowing species. It cannot count the blades visible on screen.

Trace_20261223_154633 logged 40 cover species, 117 Nanite meshes and 42 assigned materials over the ride. Of those materials, 12 were masked, 31 two-sided and 16 flagged for world position offset (WPO). These categories overlap. Tundra grass on tussock_a/b and M_seEoW_tier_1 on bracken and ferns use all three features and cast shadows. Several smaller tuft and clover species have masked animated materials but already cast no cover shadows. M_DIHidden appears in billboard slots on 41 meshes. A slot assignment alone does not establish raster cost.

Tools/map/ue_foliage.py builds scanned grass materials with a 0.33 opacity clip, a two-wave wind function with a slow gust, per-instance colour variation, ground blending, wetness and subsurface transmission. The component's wind displacement cutoff is 25 m. The opacity texture feeds the mask directly. Full base colour and lighting work cannot be charged to every shadow depth pixel. No texture, mask threshold, wind, scatter, lighting, shadow quality or distance setting was edited.

### Diagnostic method

CoverAudit requires an offscreen Development Insights run. Full logs material assignments on the existing ride. SkipShadow isolates the incremental ground-cover shadow cost by omitting only the cover shadow draws. SkipDraw also omits the cover from the main view. Scatter, placement and streaming code still run. Neither omission is compiled into Shipping. These comparisons include changes to occlusion, shading behind plants and GPU scheduling. They are estimates for the whole ground-cover actor, not exclusive costs of a particular grass shader. The graphics scopes nest and can overlap other queues. Never add them to predict FPS.

The first shadow isolation (155114) had up to 23% competing 3D usage and is excluded. The report rejects captures above 5% sampled competing activity during busy frames. The Development trace processes returned 777003 on exit as in previous investigations. All 70 ride markers, the passed ride status and exported queue events were checked. Only separate successful Shipping runs count for FPS.

| Development run | Cover diagnostic | Frames 44–48 s | Graphics ms | VSM ms | Nanite visibility ms | Base pass ms |
|---|---|---:|---:|---:|---:|---:|
| 154633 | Full | 208 | 19.207 | 2.821 | 2.371 | 1.832 |
| 155459 | SkipDraw | 218 | 18.313 | 2.666 | 1.809 | 1.770 |
| 155708 | Full | 201 | 19.848 | 2.929 | 2.453 | 1.895 |
| 155934 | SkipShadow | 209 | 19.129 | 2.805 | 2.426 | 1.883 |

Across the two controls the graphics delta for all cover ranged from 0.89 to 1.54 ms. The Nanite visibility delta was 0.56–0.64 ms. The isolated shadow run differed by 0.07 ms in VSM time compared with the average of the controls, smaller than the 0.108 ms spread between the controls. This offers little support for changing grass shadows. The full vs SkipDraw base pass difference averaged 0.094 ms. Comparing 0.894 and 1.535 ms against the whole frame misses the overlap between GPU queues, so this does not predict the gain from a production optimisation.

### Full-detail Shipping runs

RTX 4090, fixed 4K Epic DLSS Quality with ray reconstruction, hardware Lumen hit lighting, VSMs, third-person KTM, Estate at 11 am in dry weather. Both experiments change Nanite ordering globally for eligible draws, including masked grass. NearBins changes the depth interval from 10–1000 m to 1–250 m. UnsortedMask disables pixel-programmable depth bucketing. Both retain the same shader inputs and geometry. All runs verify foliage density 1, culling scale 2, scanned plants 1 and foliage quality 3. Offscreen engine frames only from 5–70 s. No generated frames counted.

| Run | Setup | FPS | 1% low | GPU mean ms | Frame p99 ms | 44–48 FPS | 44–48 GPU mean ms | Ride late |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 160207 | Control | 58.80 | 47.76 | 16.42 | 19.11 | 57.22 | 16.91 | 69.6% |
| 160405 | NearBins | 58.99 | 47.98 | 16.38 | 19.12 | 57.19 | 16.91 | 65.8% |
| 160600 | UnsortedMask | 59.00 | 50.96 | 16.37 | 19.01 | 57.17 | 16.92 | 66.8% |

**Decision.** No lock. The measured differences in the two ordering experiments were small, and neither improved the difficult section. Preserve the default renderer. No production content was modified. Single runs cannot demonstrate a reliable 0.2 FPS improvement. Night, rain, on-screen pacing and visual parity of the experiments were not tested here.

The 160207 control had a 67.95 ms frame at 68.65 s. It recorded 65.17 ms render wait, 17.17 ms GPU and 0.01 ms CPU ground-cover update. Counters can lag. These readings do not identify the blocked resource. The earlier DX12 stall was at another time. See [the remaining plan](GraphicsPlan.md).

### Reproduction

Run from the integration worktree using staged builds. Replace the example filenames for fresh captures. Export the index before the submission data. Inspect trace shutdown and completeness independently of the Shipping results.

```powershell
./Tools/graphics/ShippingKTM.ps1 -Insights -CoverAudit Full
# Repeat using SkipShadow and SkipDraw, then Full again.
foreach ($ride in 'Trace_20261223_154633','Trace_20261223_155459','Trace_20261223_155708','Trace_20261223_155934') {
    ./Tools/graphics/ExportRide.ps1 -Ride $ride
    ./Tools/graphics/ExportRide.ps1 -Ride $ride -Submission
}
python Tools/graphics/cover_report.py Saved/Phase2/Trace_20261223_154633 Saved/Phase2/Trace_20261223_155459 Saved/Phase2/Trace_20261223_155708 Saved/Phase2/Trace_20261223_155934
foreach ($mode in 'Default','NearBins','UnsortedMask') {
    ./Tools/graphics/ShippingKTM.ps1 -RenderTrial -Experiment $mode
}
python Tools/graphics/submission_report.py Saved/Phase2/Shipping_20261223_160207 Saved/Phase2/Shipping_20261223_160405 Saved/Phase2/Shipping_20261223_160600
```

## Ranger night thunderstorm, 23 December 2026

The RTX 4090 missed the 16.67 ms deadline on most frames after Flowduro closed. Keep the track upload optimization for CPU cost. The two GPU experiments did not produce a repeatable gain.

The packaged Estate run used 3840×2160 Epic, fixed DLSS Quality at 66.7%, ray reconstruction, 200% draw distance and no dynamic resolution. Frame generation was requested. Results count engine frames only. This offscreen test cannot measure monitor pacing. The 48-second drive starts after warm-up at 01:00 with both dipped lamps on. The camera follows the Ranger and switches to the driver position at 24 seconds. Timing includes the switch. The test camera does not possess the truck or exercise the full mirror path. No screenshots were taken during these runs.

For consistency with the earlier storm run, the table covers seconds 2 through 48. The 1% low is 1000 divided by the mean duration of the slowest 1% of frames. Misses are frames above 1000/60 ms. The scripted input uses the same seeds, but the path can vary with frame timing. The Ranger stopped early in solo2 and merge3. Use the moving frames for rut comparisons.

| Run | Rendered fps | 1% low | Median GPU ms | p99 ms | Worst ms | Misses / frames |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| solo1 | 52.88 | 35.59 | 18.33 | 24.29 | 57.97 | 2325/2432 |
| solo2 | 53.05 | 35.61 | 18.18 | 24.33 | 66.16 | 2343/2441 |
| solo3 | 51.74 | 35.89 | 18.69 | 24.78 | 53.67 | 2307/2380 |
| async1 | 52.31 | 30.30 | 18.50 | 25.42 | 59.20 | 2303/2406 |
| tiles4 | 53.54 | 36.44 | 18.13 | 23.77 | 53.37 | 2356/2463 |
| tiles4b | 51.80 | 34.98 | 18.66 | 25.33 | 54.03 | 2301/2382 |
| rut1 | 52.45 | 35.12 | 18.45 | 24.71 | 51.86 | 2321/2412 |
| merge1 | 51.98 | 35.18 | 18.61 | 25.20 | 55.64 | 2303/2392 |
| merge2 | 51.81 | 37.06 | 18.68 | 23.75 | 56.91 | 2322/2383 |
| merge3 | 52.18 | 37.76 | 18.46 | 23.04 | 54.44 | 2353/2400 |

The solo runs used the original rendering and upload paths. The async1 build scheduled MegaLights volume, sample generation and light power changes on async compute. The tiles4 builds used four Lumen reflection tiles per compaction group instead of sixteen. The rut1 build tried parallel ground survey reads. All three changes were removed.

In the merge runs, the rut window combines overlapping or adjacent rectangles only if their union exactly fills the combined rectangle and they use the same wrap offset. All original depth, puddle and shading samples remain. Above 3 m/s median rut time was 1.46 ms in solo2 and 0.89, 0.92 and 0.95 ms in the three merge runs. The pooled render rate was 52.55 fps for the controls and 51.99 fps with merging. There was no overall fps improvement. Ground tests cover repeated contacts and texture seams. The recurring camera transition stall remains unresolved. A GPU and CPU trace covering seconds 23–25 is needed to attribute time outside world tick.

To reproduce, use a clean run folder without spaces for each run and launch the staged Shipping executable with these arguments. Local measurements are in Saved/Phase2/StormRun under the run names above.

    /Game/Maps/Estate -d3d12 -sm6 -DIStormBench -DISettings -DIQuality=3 -DIResX=3840 -DIResY=2160 -ResX=3840 -ResY=2160 -DIWindowMode=2 -ForceRes -RenderOffScreen -DIWeather=storm -DIClock=1 -DIWeatherSeed=1 -DIConditionSeed=1977 -unattended -nosplash -DINoUpnp -UserDir=<run-folder> -DIRainDrive=<run-folder> -DIRainDriveKind=ranger

## Cab switch follow-up, 23 December 2026

The same Ranger run now centres the rut, puddle and wet-track windows on the truck for attached cameras within 15 m. Resolution, update cadence and texture dimensions are unchanged. Free cameras still use the eye. A part label can wait while mesh data loads asynchronously.

Insights showed two synchronous HUD shape reads of 32 and 26 ms in the original development test. Removing those exposed a second spike when the surface windows jumped from chase to cab. The scripted camera leaves the character on foot, so the HUD timings do not establish the cost of a possessed truck with mirrors.

For Development traces include `-EnablePlugins=DLSS`. The first two traces used TSR despite the requested DLSS setting. In profile3 the NGX log confirmed Quality with ray reconstruction from 2562×1441 to 3840×2160. GPU graphics frames averaged 21.32 ms in the sampled window outside the switch. DLSS took 4.36 ms, shadow depths 2.75 ms, Nanite visibility 2.32 ms and deferred lighting 2.22 ms. Async compute overlaps graphics. Disabling software VRS for full-rate shading in fullRate1 gave 52.07 fps and was reverted.

Shipping results use seconds 2–48 and the peak frame in the first 150 ms from the camera cut. These are rendered frames without generated frames.

| Run | fps | Median GPU (ms) | p99 frame (ms) | Cut peak (ms) |
| --- | ---: | ---: | ---: | ---: |
| beforeCab | 52.64 | 18.40 | 25.46 | 56.83 |
| cab1 | 52.76 | 18.40 | 23.91 | 22.53 |
| cab2 | 52.78 | 18.39 | 23.62 | 20.33 |

The repeatable cut spike is gone in this test. Median GPU time still exceeds the 16.67 ms budget. A locked 60 fps remains unverified.

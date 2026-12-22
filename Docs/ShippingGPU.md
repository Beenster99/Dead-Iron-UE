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

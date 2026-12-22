# Phase 2 · packaged Win64 Shipping benchmark

22 December 2026 · 0.22.0 graphics integration · UE 5.8 · RTX 4090

Open **Dead Iron - Phase 2 Shipping Trial** on the desktop for normal play. The shortcut launches the packaged game directly with the 2048 MB ray-tracing geometry pool used by the integration trial. It uses a separate profile under `Saved/Phase2/Play`. Use 3840 × 2160, Epic, DLSS Quality, ray reconstruction, 200% draw distance and Fixed 60 off. The earlier Full Game Graphics Trial shortcut launches the development build.

## Results

| Ride | Rendered FPS | 1% low | GPU mean | Frame p99 | Worst frame | Frames over 16.67 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Earlier development repeat (RideStage2) | 52.78 | 36.67 | 18.18 ms | 24.13 ms | 41.68 ms | 98.0% |
| Shipping 135753 | 57.07 | 30.95 | 16.79 ms | 22.53 ms | 145.73 ms | 84.9% |
| Shipping 140140 | 57.03 | 46.06 | 16.92 ms | 20.56 ms | 29.30 ms | 88.6% |

The final executable also completed a validation ride (140728) with the expected settings and normal Nanite binning. Its 25.32 FPS is excluded from the table. Another 3D application was active, with 59% GPU usage remaining after exit and Windows GPU counters identifying PioneerGame. The first two rides used the initial Shipping executable. The final revision adds extra diagnostic checks and the standalone trial launcher option for the same geometry pool. An idle-GPU timing of this exact revision is still outstanding. The runner now checks GPU usage before launch.

Both initial Shipping rides covered about 1.16 km during the measured 65 seconds. The first run spiked at 8.56 seconds and the repeat did not. A cold cache is possible, but the available counters cannot assign the cause. The repeat's sustained cost exceeds the 60 FPS budget even without that spike. The packaging comparison is between separate launches, not a measurement of editor overhead alone.

The automated route uses the KTM 1390 SA in third person at 40 mph on Estate, dry at 11 am. Each test runs offscreen for 70 seconds. Discard the first five seconds, calculate FPS from mean frame duration, and calculate the 1% low from the mean duration of the slowest 1% of frames. Frame generation is requested. Generated images, display pacing and input latency are outside these figures.

## Rendering checks

Each ride records its viewport and runtime console variables at the end of the run. Checks include 3840 × 2160, Epic groups, 66.7% DLSS Quality, dynamic resolution off, ray reconstruction, Lumen hardware tracing, hit lighting, virtual shadows and 2× view distance. The NVIDIA libraries were loaded. A separate screenshot run (135951) shows textured road, ruts, vegetation and clouds at all four checkpoints. The cook reported sampler overflow on two SM5 terrain materials. This test used DX12 SM6. The SM5 path remains unresolved.

An alternate Nanite shading bin size in an experimental binary produced a black dotted grid. The game's DarkWatch diagnostic also temporarily changed lighting while investigating it. Exclude the entire Schedule run from comparisons. The final executable contains no scheduling experiment. The standard binning mode and all lighting settings remain in place.

## Reproduction

From the integration worktree run `Tools/graphics/ShippingKTM.ps1` after staging. Add `-Shots` only for a separate visual check. Each run gets its own timestamped user directory under `Saved/Phase2`. Inspect `Saved/BikeSettings.txt`, `Saved/BikeRide.csv`, `modules.txt` and `gpu.csv` inside it. The CSV columns are elapsed seconds, frame ms, speed in m/s, game ms, render ms, GPU ms, road index, X and Y in cm, and steering error in degrees.

The build uses the Win64 Shipping game target with Estate and Baked cooked, staged with Pak and IoStore under `Saved/Phase2/Stage/Windows`. It is an internal test package. No release version or multiplayer build number was published.

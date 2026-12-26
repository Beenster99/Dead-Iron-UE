# Phase 3 GPU and hitch investigation

23 December 2026 · RTX 4090 · driver 621.47 · UE 5.8 · graphics integration 1fd639286

## Setup

The staged Night Shipping package used executable SHA-256 `DA638083A8F7BE8A611838CD57CB9F711E5A6276513B9AE33D18AFB22C0C25D0` and content index SHA-256 `469B53CB832813C809D342639DD9DD8E4C9969A0F85185A035D122B790A41EF0`. All timed rides used the same package and separate profiles under `Saved/Phase2`.

The third-person KTM rode the Estate road at about 40 mph in dry weather at 11 am. Weather and condition seeds were 1 and 1977. The launcher checked GPU load before each run. The game used 3840×2160 Epic, fixed 66.7% DLSS Quality, ray reconstruction, hardware Lumen hit lighting, virtual shadow maps, 200% draw distance, full-density scanned vegetation and a 2048 MiB streaming pool. Engine frames were measured offscreen. Frame generation was requested. Displayed and generated counts, input latency and monitor pacing are unknown.

## Shipping measurements

Each row includes all engine frames from 5 seconds through the end of the ride. The 1% low is 1000 divided by the mean of the slowest 1% of frame times. P99 and worst use milliseconds. Late means over 1000/60 ms. Peak memory covers the whole device.

| Run | Override | Peak MiB | Other 3D peak |
|---|---|---:|---:|
| 194007 | Control | 14277 | 0% |
| 194209 | Control | 14115 | 0% |
| 194359 | Control | 14010 | 0% |
| 195102 | r.Nanite.AsyncRasterization=0 | 14010 | 0% |
| 195249 | r.Lumen.Reflections.AsyncCompute=0 | 13914 | 0% |
| 195437 | d3d12.ReservedResourceHeapSizeMB=64 | 14071 | 0% |

### Full route

| Run | FPS | 1% low | GPU ms | p99 | Worst | At (s) | Late | Late % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 194007 | 59.24 | 34.65 | 16.24 | 18.96 | 165.36 | 27.39 | 2140/3852 | 55.6% |
| 194209 | 58.42 | 50.62 | 16.51 | 19.30 | 21.07 | 42.90 | 2886/3799 | 76.0% |
| 194359 | 59.42 | 51.56 | 16.27 | 18.79 | 20.80 | 31.26 | 2285/3863 | 59.2% |
| 195102 | 58.92 | 50.51 | 16.40 | 19.28 | 21.15 | 45.90 | 2570/3831 | 67.1% |
| 195249 | 59.28 | 51.42 | 16.33 | 18.79 | 21.79 | 26.63 | 2392/3854 | 62.1% |
| 195437 | 59.20 | 50.88 | 16.32 | 19.05 | 23.06 | 26.65 | 2378/3849 | 61.8% |

### 44-48 seconds

| Run | FPS | 1% low | GPU ms | p99 | Worst | At (s) | Late | Late % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 194007 | 58.27 | 49.10 | 16.64 | 19.58 | 20.41 | 47.40 | 183/233 | 78.5% |
| 194209 | 57.20 | 49.85 | 16.88 | 19.33 | 20.42 | 47.41 | 214/228 | 93.9% |
| 194359 | 57.76 | 48.95 | 16.75 | 18.98 | 20.74 | 44.38 | 199/231 | 86.1% |
| 195102 | 55.85 | 48.24 | 17.31 | 20.05 | 21.15 | 45.90 | 219/223 | 98.2% |
| 195249 | 57.70 | 50.00 | 16.80 | 19.19 | 20.07 | 47.40 | 202/231 | 87.4% |
| 195437 | 56.36 | 48.70 | 17.14 | 19.61 | 20.65 | 47.39 | 215/226 | 95.1% |

### Waypoint 196

| Run | FPS | 1% low | GPU ms | p99 | Worst | At (s) | Late | Late % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 194007 | 58.06 | 49.20 | 16.69 | 20.01 | 20.32 | 45.90 | 10/13 | 76.9% |
| 194209 | 56.88 | 51.95 | 16.87 | 19.11 | 19.25 | 45.90 | 13/13 | 100.0% |
| 194359 | 57.67 | 49.69 | 16.78 | 19.85 | 20.12 | 45.88 | 11/13 | 84.6% |
| 195102 | 56.26 | 47.28 | 17.20 | 20.81 | 21.15 | 45.90 | 12/13 | 92.3% |
| 195249 | 58.67 | 52.04 | 16.48 | 19.04 | 19.22 | 45.90 | 9/14 | 64.3% |
| 195437 | 56.48 | 51.26 | 17.12 | 19.44 | 19.51 | 45.88 | 13/14 | 92.9% |

### 66-70 seconds

| Run | FPS | 1% low | GPU ms | p99 | Worst | At (s) | Late | Late % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 194007 | 59.38 | 49.22 | 16.31 | 18.43 | 20.75 | 68.51 | 148/237 | 62.4% |
| 194209 | 59.14 | 50.78 | 16.35 | 19.07 | 19.87 | 67.02 | 146/237 | 61.6% |
| 194359 | 59.65 | 50.67 | 16.23 | 19.03 | 19.90 | 67.02 | 131/238 | 55.0% |
| 195102 | 59.26 | 49.61 | 16.33 | 19.06 | 20.72 | 67.03 | 152/237 | 64.1% |
| 195249 | 59.49 | 50.64 | 16.26 | 19.11 | 19.87 | 68.68 | 137/238 | 57.6% |
| 195437 | 59.65 | 51.62 | 16.25 | 18.82 | 19.59 | 69.99 | 136/239 | 56.9% |

## Intermittent stalls

The first control had nine frames over 30 ms between 26.75 and 29.78 s. The worst at waypoint 113 spent 162.72 ms waiting on the render thread, with a reported GPU sample of 16.67 ms. These counters can lag. Both subsequent controls finished below 22 ms worst. The first run used a fresh profile, as did the others. The machine's shader and file caches were not forcibly cleared. This does not prove a cold-cache cause.

The normal and slower Development rides recorded 70 and 82 one-second markers respectively. Both logged a passing ride and closed the log before exit 777003. The diagnostics use the separate Insights package (exe 6B35F5B57269, index 5F03AAE782D8). Both NGX logs confirmed 2562×1441 to 3840×2160, MaxQuality and DLSSRR. Only clean Shipping runs count toward the target.

At normal speed the worst 66–70 s frame was 22.43 ms at 68.535 s on waypoint 297. At 35 mph the same interval peaked at 21.70 ms on waypoint 263. The slower ride passed waypoints 289–313 at 75–81 s with a worst frame of 22.22 ms. Visibility waits peaked at 16.54, 15.55 and 16.57 ms respectively alongside worker GPU occlusion waits. The longest submission was 2.29 ms, the longest reserved commit 1.20 ms and the longest streaming update 1.20 ms across these three intervals. The original 67.95 ms spike remains unexplained. Neither a time nor a location trigger is established.

## GPU queue analysis

Across 209 graphics frames at 44–48 s in trace 194546 the graphics queue averaged 19.08 ms and async compute 19.11 ms. Their work overlaps. In the ten fastest versus ten slowest graphics frames, virtual shadow map rendering rose from 2.11 to 3.56 ms, Nanite visibility from 2.33 to 2.46 ms and DLSS from 4.27 to 4.52 ms. The base pass stayed near 1.84 ms. Lumen screen probes averaged 3.56 ms on compute. In the first graphics frame starting after the 45 s marker, probes overlapped the base pass and shadows, water took 0.44 ms and DLSS occupied 4.28 ms inside a much longer overlapping compute exposure scope. These durations include synchronization. They cannot be summed as potential savings.

The render thread's 13.27 ms mean visibility wait overlapped an average 13.09 ms of worker occlusion waits. The longest reserved commit was 0.95 ms in this window. No single CPU submission explains the persistent GPU cost. In the three Shipping controls, median frame times four and five ticks after sun turns were 17.22–17.51 ms. Even the other frames missed budget 54–75% of the time. Sun movement, shadow coverage and invalidation rules stayed unchanged.

## Decision and next work

Moving Nanite rasterization onto the graphics queue tested contention during the visibility and shadow passes. It reduced the 44–48 s result to 55.85 FPS. Moving Lumen reflections onto that queue put the full route and the same four seconds inside baseline variation. Using 64 MiB reserved-resource heaps instead of 16 MiB yielded 56.36 FPS in the difficult stretch. The sporadic 165 ms stall was absent in two controls as well, so this cannot establish a fix. No change qualified for the alternating three-pair confirmation or visual comparison. All overrides stayed in disposable per-run profiles. The desktop **Dead Iron - Full Game Graphics Test** still points to the measured control, using the separate Render/Play profile. No rollback is needed.

The baseline p99 frame needs a 2.12–2.63 ms reduction just to reach 16.67 ms at p99. GPU p99 alone exceeded budget by 1.36–1.84 ms. Even removing the observed 1.45 ms shadow spread would leave outstanding work and would not repair the intermittent long wait. The earlier Ranger storm remains a separate failure at 52.78 FPS. Phase 4 release validation is on hold. No claim is made for a sustained ten-minute ride, fullscreen presentation, visual parity of the discarded trials or a lock.

The smallest next investigation is a per-pass GPU capture across an ordinary frame and the two frames following a sun-direction change at waypoint 196. Identify actual shadow-page draws and the dependency between cloud shadows, sky lighting and the main view. Separately trigger a submission and residency trace on any frame over 30 ms with at least the preceding 250 ms retained. A renderer-level prototype would require a source engine build, per-page invalidation instrumentation, cold and warm captures, and comparisons for moving foliage, sun and contact shadows. Budget several engineering days for diagnosis and a prototype before parity and endurance testing. That is a planning estimate. No engine modification or visual compromise has been approved or applied.

## Reproduction

Use the integration worktree with the staged packages and an idle GPU. Run controls separately from experiments. Substitute the new trace name below. The launcher reports nonzero exit codes even if the ride completes, so check the log, settings, marker count and trace before analysing a diagnostic run.

```powershell
./Tools/graphics/ShippingKTM.ps1 -NightPackage
./Tools/graphics/ShippingKTM.ps1 -NightPackage -Experiment SerialRaster
./Tools/graphics/ShippingKTM.ps1 -NightPackage -Experiment SerialReflections
./Tools/graphics/ShippingKTM.ps1 -NightPackage -Experiment Heap64
python Tools/graphics/ride_windows.py Saved/Phase2/Shipping_20261223_194007
./Tools/graphics/ShippingKTM.ps1 -Insights
./Tools/graphics/ShippingKTM.ps1 -Insights -Slow
$ride = 'Trace_20261223_194546'
./Tools/graphics/ExportRide.ps1 -Ride $ride
./Tools/graphics/ExportRide.ps1 -Ride $ride -Submission
./Tools/graphics/ExportRide.ps1 -Ride $ride -Submission -Late
python Tools/graphics/submission_report.py "Saved/Phase2/$ride"
python Tools/graphics/late_ride.py "Saved/Phase2/$ride"
```

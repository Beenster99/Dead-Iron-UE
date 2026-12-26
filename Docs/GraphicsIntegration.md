# Draft PR · Full-game graphics integration

Local branch `codex/graphics-integration` based on `6381919af`. Hold for Simon’s playtest. No merge or publication.

## KTM follow-up · 22 December

The full-game trial now includes a ground cover streaming fix. The original truck figures below predate it. The packaged release and older Scout projects are unchanged. The target remains 60 rendered FPS at 4K Epic.

The third-person KTM 1390 test follows the Estate road near the yard at a target of 40 mph. It runs for 70 seconds at 11 am in dry weather. Statistics exclude the first five seconds. Frame timings are offscreen engine deltas. An overlay counting generated frames can show a different value. The unmodified packaged build’s short Corvano check is a separate functional test.

| Mode | Mean FPS | Last 5s FPS | Slowest 1% FPS | Game ms | GPU ms | Worst ms | Frames over 100 ms |
|---|---:|---:|---:|---:|---:|---:|---:|
| Before · Quality | 21.9 | 14.6 | 2.8 | 43.2 | 19.9 | 541.4 | 194 |
| After · Quality | 47.8 | 47.9 | 33.6 | 10.8 | 20.2 | 44.7 | 0 |
| After · Balanced | 53.3 | 52.7 | 34.4 | 10.6 | 18.0 | 44.9 | 0 |
| After · Performance | 58.4 | 60.2 | 31.6 | 10.5 | 16.4 | 73.4 | 0 |

The initial instrumented run averaged 29.19 ms per frame inside ground cover, rising to 49.45 ms over the last five seconds. With the patch, ground cover averaged 0.51 ms on the same instrumented test. Removed the temporary timers for final validation. The ground cover actor now asks for missing layers, settles plants on worker threads and reuses empty instanced components of the same species, variant and distance band. It clears the pool when graphics settings change. Density and draw distances stay unchanged. Peak spare component storage and longer rides across varied terrain still merit testing.

Use Tools/graphics/KTM.ps1 -Mode Quality in PowerShell in this worktree. Balanced and Performance are alternate test values. The test uses the saved player options for other settings. Verify 200% draw distance, DLSS with Ray Reconstruction and Hold 60 off before comparing. Each test saves a CSV under Saved/KTM_<mode>_<timestamp>. The columns are seconds, frame milliseconds, metres per second, game, render and GPU milliseconds, road point index, X and Y centimetres and steering error in degrees. The local comparison generator ktm_report.py uses this PC’s archived run names. The earlier traces include temporary probe columns.

## What to test

Start **Dead Iron - Full Game Graphics Trial** on Simon’s desktop. This runs the ordinary game menu in the separate project. Settings and saves stay in that project. Use the existing game launcher to return to main. The shortcut requests a 2048 MiB ray tracing geometry pool on this 24 GB card. The project does not force that pool size on other machines.

1. Walk from the yard into the shed and turn back towards the opening. Check adaptation, window detail, the underside of vehicles, the red wall’s indirect colour and the air above the floor. Repeat in rain and after dark.
2. Try a used vehicle, then change vehicles. Inspect glass, gauge rims, controls, seats, metal, seals, corroded edges and a perforation. Sand, fill, prime and paint the part. Check the opening and repair state after saving and loading.
3. Drive with both mirrors in sight and turn quickly past the edge of the cab. Check for stale reflections. Try a contract and a truck with a fitted crane. Check the crane after loading a save. Multiplayer and saved upgrades still need regression testing.
4. Compare the frame counter with frame generation on and off. Record displayed FPS and input response on the real screen. Offscreen tests only measure rendered frames.

## Integration notes for Claude

- Lighting selectively imports Claude’s `c91e6845c` sky, exposure, glare and shed air. No wall recolouring. The Estate wall asset in both worktrees hashed to `5D55B0DAF01E32F280851CFE80923BA812197A00B854D412F943A5E81756759D` during review.
- The northeast far-field mesh retains full fallback triangles and zero relative error for hardware rays. This addresses false terrain intersections. The local trial uses the previously verified full fallback asset. Check ray tracing memory on smaller GPUs.
- Both material builders now generate shared parents. The import counted 1,889 meshes and 4,974 slot assignments across 11 types. Shared bolt and screw geometry changes include the loose hardware. Ten extra model-specific trim meshes are still exclusive to the Scout. The other vehicles keep their original shapes and gain the shared shading and hardware.
- The defaults apply on fresh settings and reset. Existing preferences still take precedence. Bloom stores 0.50 because the game squares values below unity. A 0.50 base was logged at 0.125 after multiplication. Hold 60 controls dynamic resolution. It is off. The separate FPS cap stays off.
- The mirror guard keeps captures for near-plane crossings and for any mirror inside the viewport margin. Use `-DIAlwaysCaptureMirrors` for a control. The separate vehicle upgrade commit waits for the host’s initial list of missing parts. Retest saves, new contracts and multiplayer before accepting that commit independently.
- The first two runs precede the daylight, motorcycle and rope changes. FinalEpic includes all of them. All three use Epic. No lighting quality settings were reduced to improve the frame rate.
- Five installed bikes received shared material instances on 50 mesh groups and 480 slots. No bought geometry was added to Git. The normal bike import must already have run. The work-light lead, steel, canvas and rubber parents have spline support.
- The daytime exposure blend uses the existing daylight factor. At full daylight the histogram upper percentile moves from 80 to 85, local highlight contrast from 0.60 to 0.36 and shadow contrast from 0.65 to 0.50. At zero daylight the previous model remains active. The 4/3 adaptation speeds are unchanged. Neither light intensities nor wall colours were changed for this adjustment.

## Reproduce from a separate worktree

Use Unreal 5.8 with the matching plugins and generated content. The repository does not track all generated Unreal assets. Build DeadIronEditor Win64 Development and run the normal asset pipeline first. Run the following from the project root with PowerShell, with other Unreal sessions closed. Substitute your own engine path. A full editor is needed for the mesh editor subsystem.

```powershell
$ue = 'G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe'
& $ue "$PWD\DeadIron.uproject" "-ExecutePythonScript=$PWD\Tools\graphics\ue_integration.py" -RenderOffScreen -unattended -NoSound -NoLiveCoding -nop4
```

Check the log for `INTEGRATION READY`, 11 fleet counts and no shader failures. Repeat the integration step after a stock mesh or material rebuild. Avoid running both editors during linking.

The test scripts target this PC and branch. Use Python with NumPy. Archive old result folders before repeating, or choose a fresh phase name. Run each command after the previous one finishes. The original Ranger trace came before the upgrade timing fix.

```powershell
./Tools/graphics/Benchmark.ps1 -Vehicle ranger -phase Fleet4K
./Tools/graphics/Benchmark.ps1 -Vehicle scout -phase FleetScout4K
./Tools/graphics/Benchmark.ps1 -Vehicle ranger -phase FinalEpic
python Tools/graphics/stats.py Fleet4K FleetScout4K FinalEpic
python Tools/graphics/fleet_views.py
./Tools/graphics/Capture.ps1
./Tools/graphics/Capture.ps1 -Reference
python Tools/graphics/report.py
```

## Lighting checks

All 19 checks rendered at 1920 × 1080. Each of the eight cab cameras uses its own seat coordinates. The earlier and final images were taken in separate runs. The table counts pixels with all three 8-bit channels above 249. This is an indicator of highlight loss and includes genuinely white objects. It does not measure scene luminance.

| Cab | Earlier near-white area | Final near-white area |
|---|---:|---:|
| Carrier | 16.35% | 0.21% |
| Colossus | 4.83% | 0.00% |
| Drover | 2.14% | 0.01% |
| Gunner | 3.64% | 0.46% |
| Ranger | 7.32% | 0.48% |
| Scout | 1.33% | 0.04% |
| Surveyor | 18.54% | 0.53% |
| Wayfarer | 1.58% | 0.68% |

The median channel value below row 600 rose in seven cabs and went from 22 to 21 in the Wayfarer. The brightest spots and deep blacks still need judgement in motion. The Sixty trailer framing was widened between runs.

Both shed views were compared with a 960 × 540 path-traced reference at 128 samples and eight bounces, with reference atmosphere disabled. Real-time Lumen gives a lighter back wall and corners. Distant terrain, sky and ground shading still differ. Path tracing is a diagnostic here. The desktop shortcut runs Lumen.

## Offscreen results on the RTX 4090

3840 × 2160 Epic, DLSS Quality and Ray Reconstruction, 200% draw distance, hardware Lumen. The first three seconds of each phase are excluded. No second Unreal process appeared in the sampled data. The displayed frame rate with frame generation remains unmeasured.

| Vehicle and phase | Rendered FPS | Frames over 16.67 ms | Worst frame ms | Mean GPU ms | Mean game thread ms |
|---|---:|---:|---:|---:|---:|
| Ranger rapid turns | 55.0 | 55.83% | 540.4 | 16.9 | 9.4 |
| Ranger dry driving | 39.7 | 95.33% | 206.2 | 23.2 | 18.4 |
| Ranger day storm | 34.9 | 97.49% | 208.7 | 25.6 | 23.9 |
| Ranger night storm | 33.0 | 98.04% | 332.7 | 26.3 | 26.5 |
| Scout rapid turns | 56.0 | 58.38% | 105.5 | 16.9 | 9.4 |
| Scout dry driving | 37.8 | 94.54% | 235.5 | 23.4 | 21.3 |
| Scout day storm | 26.0 | 99.93% | 595.1 | 26.1 | 37.9 |
| Scout night storm | 28.0 | 99.19% | 475.2 | 26.0 | 34.0 |
| Final Ranger rapid turns | 56.0 | 58.99% | 101.8 | 16.9 | 9.3 |
| Final Ranger dry driving | 39.0 | 95.30% | 232.2 | 23.2 | 20.2 |
| Final Ranger day storm | 33.8 | 98.86% | 264.4 | 25.3 | 26.9 |
| Final Ranger night storm | 31.9 | 99.67% | 362.2 | 26.0 | 29.3 |

In the initial Ranger and intermediate Scout runs, route progress in the 100-second dry section reached 219.97 m and 299.96 m respectively, both short of the 300 m test threshold. Total route progress including storms reached 456 m and 612 m. The longest recorded Scout storm frame was 595 ms near a distant contract spawn and synchronous asset loading. The log alone cannot assign that entire stall to the spawn.

The final Ranger covered 219.97 m of the route during the dry leg and 452 m overall. The sessions report CommonUI viewport routing and missing Chaos Cloth editor nodes, also present in the earlier standalone trial. They are outside this graphics patch. Check menu input and canvas simulation during playtesting.

## Release decision

Hold. The target is a 16.67 ms frame at Epic. Both GPU cost and intermittent game-thread work exceed it. The two vehicles and contract types differ. These runs cannot measure the isolated speedup of any one change. Profile the game thread during distant contract spawns, world streaming and rain, then compare the same vehicle and contract seed in a packaged build. Verify displayed frame pacing separately on the monitor.

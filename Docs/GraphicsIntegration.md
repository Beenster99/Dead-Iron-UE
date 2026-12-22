# Draft PR · Full-game graphics integration

Local branch `codex/graphics-integration` based on `6381919af`. Hold for Simon’s playtest. No merge or publication.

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
- The timed runs precede the final steel spline usage correction. The cable fix affects the steel parent on ropes. No lighting or quality changes were made to chase FPS.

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
python Tools/graphics/stats.py Fleet4K FleetScout4K
python Tools/graphics/fleet_views.py
./Tools/graphics/Capture.ps1
./Tools/graphics/Capture.ps1 -Reference
python Tools/graphics/report.py
```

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

Route progress in the 100-second dry section reached 219.97 m and 299.96 m respectively, both short of the 300 m test threshold. Total route progress including storms reached 456 m and 612 m. The longest recorded Scout storm frame was 595 ms near a distant contract spawn and synchronous asset loading. The log alone cannot assign that entire stall to the spawn.

## Release decision

Hold. The target is a 16.67 ms frame at Epic. Both GPU cost and intermittent game-thread work exceed it. The two vehicles and contract types differ. These runs cannot measure the isolated speedup of any one change. Profile the game thread during distant contract spawns, world streaming and rain, then compare the same vehicle and contract seed in a packaged build. Verify displayed frame pacing separately on the monitor.

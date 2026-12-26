# Dead Iron graphics plan

23 December 2026 · codex/graphics-integration · UE 5.8 · RTX 4090

**Phase 3 screening is complete. The performance target is still open.** [The six Shipping rides and two diagnostic traces](Phase3GPU.md) did not qualify a change for confirmation. Phase 4 release validation remains on hold. Phase 2 identified two separate problems. The ride regularly exceeds the frame budget, especially around waypoint 196. Intermittent stalls can also take several frames' worth of time. The current build stays on the integration branch. Simon tests it before any merge and explicitly decides whether it is ready.

## What counts as success

- Keep 3840×2160 output, Epic, DLSS Quality at fixed 66.7% internal scale, ray reconstruction, hardware Lumen hit lighting, virtual shadow maps, 200% draw distance, full vegetation density, scanned plants and the same camera and post-processing preferences. Preserve light movement, material colours, grass motion and shadow coverage. No dynamic resolution or fallback preset.
- The engineering target is **every measured engine frame within 1000/60 ms**. Score uncapped to expose headroom. The benchmark excludes only the declared five-second startup window. Keep hitches in the results. Report average, 1% low, p99, worst, count and percentage over budget. Report generated and displayed frames separately.
- Record build and content identifiers, scene, weather, vehicle, camera, route, driver, settings, VRAM and other GPU activity. Start on an idle GPU. Flag and repeat contaminated runs. Keep first-use shader and streaming behaviour visible in a separate cold-start test.
- A failed target remains a failed target. Document the remaining gap and stop for a decision if a phase exhausts its tests. Do not trade visual quality for a pass.

## Phase 2 — Establish costs and rule out weak changes

**Status — investigation complete, performance target open.** [Detailed results](ShippingGPU.md) include paired ground-cover captures and full-quality Shipping tests. The latest control averaged 58.80 FPS and 57.22 FPS at 44–48 s. Its p99 frame was 19.11 ms, approximately 2.44 ms above budget. Changing masked-material depth ordering recovered at most 0.20 FPS overall and did not improve the difficult section.

Keep current playable settings. Retire broad grass shadow changes, density cuts and further sorting permutations from the current test list. The ground-cover visibility pass merits targeted work only if another trace identifies a specific expensive draw. The single 67.95 ms frame at 68.65 s needs separate investigation.

## Phase 3 — Recover GPU headroom and identify the hitch

1. **Establish a matched baseline.** Use three 70-second Shipping rides on the Estate with the same third-person KTM, speed near 40 mph, 11 am dry weather and fixed seeds. Record 5–70 s, 44–48 s, waypoint 196 and 66–70 s separately. Keep camera path and sun phase aligned as closely as possible.
2. **Trace the long wait.** Capture up to five diagnostic passes around 68.65 s. Align game, worker, render, RHI submission and GPU timelines with streaming cells, resource commits, PSO creation, occlusion queries and fences. Compare with ordinary frames. Vary route speed once to distinguish a waypoint trigger from a periodic task. If the stall does not recur, retain the trigger and label the cause unresolved.
3. **Find GPU work that actually delays the frame.** Compare slow and typical frames across graphics and async compute queues. Measure shadow rebuilds separately from normal frames. Check Nanite visibility, masked overdraw, Lumen probes, water and DLSS queue dependencies. Prioritise redundant passes, duplicate uploads or avoidable serial waits. Do not add overlapping pass durations. Do not disable ray reconstruction, shadows or render features to claim a saving.
4. **Test changes individually.** Start with at most three evidence-backed candidates. Alternate three controls with three candidate rides for each promising change. Compare distributions and worst frames as well as averages. Retain a change only if gains repeat beyond control variation, with no new hitches, visible differences or unbounded memory growth. Revert only experimental edits from this work.
5. **Decision.** Publish a candidate build and timing table with the remaining gap. If the dry route still fails after these tests, report the limiting work and cost of a larger redesign before extending the optimisation campaign. Phase 4 can still document failures, but the candidate stays on hold.

## Phase 4 — Validate the playable game and get sign-off

Use the **Dead Iron - Full Game Graphics Test** desktop shortcut for the current isolated build. Verify its target and version again before testing a new candidate. Keep the separate trial profile and preserve main saves.

| Test | Coverage | Evidence |
|---|---|---|
| Driving | Repeat the KTM reference route, then a sustained 10-minute run through streaming boundaries. Repeat in a truck with a matched contract seed. | Engine frame times, GPU and VRAM trend, worst locations, repeatability |
| Weather and light | Fair daylight, heavy rain, night with headlights, transitions into and out of the red shed | Paired captures, shadow stability, reflections, exposure recovery, wet ground |
| Camera and vehicles | First and third person, rapid pans, close foliage, Scout cabin and exterior, KTM and truck | Video for flicker, ghosting, grass popping, wind, tyre tracks and shadow contact |
| Presentation | Real fullscreen 4K on Simon's monitor, frame generation off and on, normal uncapped preference and a separate 60 FPS pacing check | Engine and displayed frame times, input feel, visible stutter, cold and warm launches |

Compare against the unchanged integration reference at the same location, weather and time. Include the current 5, 23, 45 and 61 s image checkpoints. Recheck every reported regression. Keep performance failures and visual failures separate.

**Handover.** Provide one clearly named shortcut, build identifier, test instructions, before/after evidence, remaining issues and rollback instructions. Simon plays the candidate. Merge only after explicit approval. If quality or performance fails, leave main unchanged and list the smallest reproducible follow-up.

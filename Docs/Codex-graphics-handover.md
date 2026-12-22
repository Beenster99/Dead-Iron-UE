# Handover to Codex: graphics and performance

Written 22 Dec 2026 when the person handed the whole graphics and performance area to Codex. Claude's lighting,
weather and frame-rate threads have stood down from it. This page is where things stand, the rules the person
has set, and how to get work merged. Main was at `f9f23a4d` (PR 774) when it was written.

## 1. Where things stand

The game is not shippable on frame rate. **0.22.0 (build 45, main `6381919a`, 21 Dec) failed the release gate:**

| Part of the play check | avg fps | 1% low | Worst frame |
| --- | --- | --- | --- |
| shed on foot (day) | pass | pass | **286 ms** (near a ray tracing `IsEvicted` ensure report) |
| drive (Ranger on the estate track) | 45 | **35** | |
| rain (heavy rain, thunder, lamps on) | 42 | **28** | **197 ms** |
| night (23:00, raining) | 42 | **27** | |

The loading check also failed (1% low 44.7, 18 hitches over 50 ms). Earlier builds for comparison: 0.20.2 drive
39/28, rain 31/28, night 34/32; 0.21.0 drive 46/36, rain 41/30, night 43/31.

Caveat: the play check's drive has only ever covered about 224 m (the Ranger never left first gear), so it times
very little new ground. Draft **PR 764** (branch `claude/project-thread-sri5id`) fixes the shift point (shifts at
60% of max revs, was 85%) and was going on to the render-thread-bound frames (GPU 20-23 ms) seen in 0.21.0.
Take that branch over or close it, your choice; say which in your PR.

Outdoors the frame is **GPU bound**: driving, the game thread's 22 ms is 13.6 ms `ReflexSleep` waiting on the GPU.

## 2. The release gate (what "done" means)

From the person after 0.20.1 (18 Dec): no build is called ready until the **packaged exe** has had a few minutes
of real play at **4K Epic** (shed, drive, night) and passes:

- **no frame over 100 ms**,
- **1% low of at least 40 fps** in every part,
- no repeating hitches (frames over 33 ms and 2.5x the part's median more than once in 12 s, or four or more at a
  steady beat).

That is `Tools/play_test.ps1 -Game <exe>` (package.ps1's `play` check; `Game/DIPlayTest.h`). It starts the
packaged game with the player's own saved settings (`-DISettings`), Epic (`-DIQuality=3`) at 3840x2160, through
Start Solo, then about 4.5 minutes: `play:shed` 70 s, `play:drive` 100 s, `play:rain` 60 s, `play:night` 60 s.
The drive also fails under 300 m. Full description: `Docs/Releases.md` "The play check". Do not relax these
numbers; they are the person's.

The person's machine is **Si-Beast: RTX 4090, 4K 120 Hz HDR screen.** They normally play 4K Epic.

## 3. Frame-rate findings so far

Read `Docs/Performance.md` first; results and Insights region exports are in `Docs/perf-runs/2026-12-19-sweep1..6/`.

**Tool:** `Tools/perf_sweep.ps1 -Game <exe>` (or `-Editor <UnrealEditor.exe> -Project <copy>\DeadIron.uproject`,
plus `-Trace`, `-SpawnsOnly`, `-OffScreen`). It runs the play check with `-DIPlaySweep` and a CSV capture:
a census (what ticks, what's drawn, non-Nanite triangles by owner, ISM counts, Niagara, lamps), then each line of
`Data/Perf/sweep.txt` toggled for 6 s against a base timed every five tries (dynamic resolution held off, weather
held dry), then every truck kind spawned twice. `Tools/perf/csv_sweep.py` splits the CSV per try. Insights regions
are `play:<part>`, `try:<label>`, `spawn:<kind>:<first|again>`. Timing runs need the GPU to themselves (see 6).

**Sweep 2 (DLSS-RR, player settings, dyn res off):** 30.2 ms parked, GPU 26.2 ms. GPU ms saved by turning one thing
off at a time (diagnostics only, none of these is a fix):

| Off | GPU ms |
| --- | --- |
| static meshes (trucks, rocks, shed: trucks own 1.3-1.5M **non-Nanite** triangles + 0.5M procedural dent twins) | 6.2 |
| half resolution | 4.7 |
| DLSS's own pass (ray reconstruction 3.3 of it) | 4.2 |
| shadows | 3.3 |
| sun held still (every 0.1 deg sun step redraws every VSM page; also 7 ms off the 1% low) | 2.3 |
| clock stopped | 2.1 |
| Nanite tessellation | 1.8 |
| volumetric clouds | 1.7 |
| MegaLights | 1.7 |
| volumetric fog | 1.4 |
| trees out of the ray scene | 1.1 |

Obvious leads: get the trucks onto Nanite (or otherwise cut their raster cost), and stop the sun's 0.1 deg steps
from invalidating the whole VSM twice a second (it is still as it was).

**Already fixed (don't redo):** the spate switched WPO on for all 46 ground tiles (+4.8 ms of shadows); now only
hole tiles evaluate WPO, Rigid (`Map/DIShadowCache`). Shed (PR 618/621, `Docs/Lighting.md` "Shadow cache"): unseen
cloth sleeps (`di.ClothSleep`), ground/truck WPO off when still, traced reflections capped at roughness 0.3
(`r.Lumen.Reflections.MaxRoughnessToTrace=0.3`, the person's choice). 19 Dec the person chose two "small
trade-offs": Epic sun VSM `ResolutionLodBiasDirectional 1` (in `Data/Lights/quality.json` tier 3) and
ground/snow displacement fading by screen size. They did **not** choose: cloud shadow map off, ray reconstruction off.

**Spawn hitches (game thread):** a truck spawn held the game thread 50-750 ms. Fixed: `DIConditionLook::Press` on
the thread pool (sixty 748 -> 24 ms), part shapes read ahead (colossus 1,063 -> 124 ms), wreck shapes ParallelFor.
Still open: `.glb` part-shape reads on the game thread for a kind's first spawn. In the editor the vehicle preload
takes 90-220 s and sync-loads, so **judge first spawns on a packaged build only.**

**Other hitch leads:** the 0.22.0 286 ms shed frame next to a ray tracing `IsEvicted` ensure; the 197 ms rain
frame (19 Dec, rut patches remade in rain once cost 480 ms); the forest thread saw ~125 ms freezes under tall
spruce (streaming). PR 758's paper map top-layer draw on the game thread was suspected for 0.21.0's longer pause.
Diagnose hitches with `-ExecCmds="t.HitchFrameTimeThreshold 1000, stat dumphitches"`.

## 4. Lighting and picture

Read `Docs/Lighting.md` (physical units, IES lamps, glare, shadows, Lumen tiers, one exposure model, reference
moments, DLSS, shadow cache, dark-patch catcher) and `Docs/Weather.md`.

- **Reference tool:** `ADILightRef` (`Source/DeadIron/Lights/DILightRef.h`), `Data/Lights/moments.json` (16 moments:
  dawn glen, noon yard, shed outside/inside, walk in/out, drizzle moor, shower hill, storm dusk, golden wet track,
  spruce noon, moonlit, moonless, shed night, cab day/night). `Tools/lights/light_ref.ps1 -Tag <t> [-Against <t>]
  [-Quality N] [-Albedo]` shoots each moment in the game and with Unreal's path tracer;
  `Tools/lights/light_ref_report.py` writes per-moment sheets and report.json (stops off truth, darks, grit,
  clipped/crushed share). It passes `-DINoLightning -DIWeatherSeed=1`. `-Albedo` shoots G-buffer base colour
  (DLSS off) for the albedo audit; `Tools/lights/albedo_check.py` checks shed skins against real ranges.
- **Tiers:** `Data/Lights/quality.json` (read when settings apply, no rebuild): tier 3 Epic, tier 4 Cinematic (top
  tier for a 4090). PPV Lumen figures plus cvars via `Lights/DILumenQuality`. Lumen HWRT GI and hit-lit
  reflections are on (`r.DynamicGlobalIlluminationMethod=1`). MegaLights is on project-wide.
- **LightBudget** (`Source/DeadIron/Sim/Weather/LightBudget.h`, `ADISky::GetLightBudget`) is shared with weather:
  per frame, from the **drawn** cloud, sun after cloud, sky above/at base, base colour, haze, cloud-shadow
  transmittance (never 0), night moon + star floor. DISky uses it as a **target** (Unreal's lights are already
  attenuated by atmosphere and cloud): white balance from `Budget.WhiteK`, sun strength/shadow/spec from
  `BeamClosed` + `SunThrough`, night floor. Don't edit `Sim/Weather/Torque` (verbatim copy); tune in DISky.
- **Merged PRs:** 733 (night floor 0.01 lux any moon, white balance from budget, bounded sun colour), 745 (night eye,
  Cinematic short-range AO back on screen traces), 771 (weather: cloud shadow from the drawn cloud, sky luminance),
  774 (sun from drawn cloud, night cloud-shadow cap, real shed albedos, eye 4 up/3 down stops per second, softer
  glare, `-Albedo`). Round 6 against the path tracer: most moments within about 0.15 stops.
- **After 774, before judging pictures** a copy needs `Tools/shed/ue_shed.py`, `Tools/shed/ue_shed_air.py`,
  `Tools/lights/ue_import_glare.py` and `ue_build_baked.py` (M_BakedGround) run.
- **Open faults:**
  - storm dusk about -0.36 stops vs the path tracer;
  - shed floor too bright in noon shade (+0.30 stops; vol fog only +0.11 of it, sky light 35-40% share, Lumen
    quality no effect); outdoor noon shade/sun ratio 0.69-0.73 vs path tracer 0.53-0.59 (shade too bright);
  - green glow on distant trees (storm dusk, night cab): suspect Lumen surface cache / far foliage;
  - path tracer draws the **Megaplants coarse fallback** meshes (and `Nanite.Mode 1` drops trees from it
    entirely), so tree-heavy truths are unreliable;
  - dawn sky clipping 19-21% (60-70% of the sky), dawn fog 4.1x vs path tracer 2.5x (weather side);
  - albedo: 26-48% of outdoor pixels below 0.03 albedo, red-heavy bias (ground layers, crevices, wetness); shed
    walls the main red bounce; cab 11% under 0.03;
  - overcast-night purple glow from the cloud fill, drizzle grain, low-sun bands on far hills (VSM), stars as
    vertical streaks in storm skies, HDR calibration, noise floors, a clean 4K timing.

## 5. The person's standing rules

- **Fix the whole picture, never instance by instance.** Find root causes and fix them for **all settings**
  (test sweeps at 4K Epic, Cinematic, High and 1440p), not tuned to one setting or one shot they happened to send.
  When they show examples, they are examples, not the list.
- **Photoreal AAA, best approach first.** Use Unreal's full power. If a cheaper option exists, present it
  explicitly as an option; never silently pick a cheaper technology or swap a named tech (Niagara, Lumen, Nanite,
  VSM) for an easier substitute. Quality-lowering trade-offs need the person's choice.
- **Night is never pitch black**, whatever the moon is doing (night floor 0.01 lux; a moonless night is "just
  visible").
- **Frame generation is a player on/off option** (the person, 22 Dec: "an option I should be able to switch on or
  off"). They usually switch it on only because of the frame-rate problems, so it is not a fix: the release gate
  must pass with it off. Note the code still turns it on by default for saved settings since 18 Dec
  (`FrameGenDefaulted` in the settings, dynamic resolution budget 16 ms with it on; `Docs/Lighting.md` "Lumen
  quality by tier"); bring that in line with the person's rule and say so in your PR. Reflex is a player option too.
- **Fab / Megascans assets are never committed** to the repo (they install on the PC from each copy's Fab folder
  via install_scans). Unreal content is built by the `Tools/` scripts; hand-made editor assets go in
  `Content/Authored` (Git LFS).
- Look targets: Arc Raiders and MS Flight Simulator 2024; natural, realistic, not gamey.
- No console commands for players; tests must be automatic.

## 6. How to work with us

- Branch `codex/<topic>` from `main`, open a PR into `main`. Never push to `main`, never force-push others'
  branches. Our CI runs, Claude reviews, and **the person OKs the merge.**
- Keep PRs to one subject each where you can; say in the PR which open fault or finding it addresses and what
  you measured before and after (tool, settings, build).
- **Si-Beast** (the person's PC) has editor copies `G:\Dev\Dead-Iron-UE-A` .. `-E` (git worktrees of
  `G:\Dev\Dead-Iron-UE`, which is the Releases packaging copy and not a work slot). Before touching it, book in
  `/mnt/project-files/pc/slots.md` (the person can show you it): a copy, plus COMPILE for C++ builds, SCREEN for
  anything on the visible viewport, GPU-EXCLUSIVE for timed runs, RAM-HEAVY for estate builds. Launch every editor
  or `-game` run with `-LiveCoding=0`. Never run `ue_build_workshop.py` with `-nullrhi`. Frame times from a shared
  GPU are invalid.
- Builds: only when the person says go; Releases packages from main with `Tools/release/package.ps1`, which runs
  the play check. The person deletes old builds on G: themselves.
- Project memory on Claude's side (fps-outdoor, one-picture, lighting-plan, lighting, shed-perf) holds more history;
  ask the person or open a question on your PR if you need something from it.

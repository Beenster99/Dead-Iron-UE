# Exhaust smoke, steam and heat haze

Owner: the exhaust thread ("Improve exhaust smoke and heat haze"). Folders: `Source/DeadIron/Sim/Exhaust/`
(plain C++: the look and the plume), `Source/DeadIron/Exhaust/` (Unreal: drawing it, the hands-off check),
`SimTest/Exhaust/`, `Data/Exhaust/`, `Tools/ue_build_exhaust.py`, `Tools/exhaust_test.ps1`. Player's side:
the help topic `exhaust-smoke`.

## What the player sees

The smoke from a truck's stack comes from her real engine state, every frame, on every machine:

| Look | When | From |
|---|---|---|
| Black, thick | Big trucks and old engines when they pull; any diesel over-fuelled (a turbo still catching up, a hard pull) | The engine model's black share (`Sim/Fix ExhaustSmoke`), made darker and thicker by how sooty her kind is, plus the soot a sooty kind always puts out under load |
| Charcoal grey | A small newer engine over-fuelled | The same black share, coloured by a clean kind's charcoal |
| Pale grey | Cranking, cold starts, running rough | The engine model's white share (unburnt fuel) |
| Grey-white mist, short-lived | A cold engine (water under 45 C) in cold or wet air | Coolant temperature, the air's, the weather's rain |
| Blue-grey | Burning oil: worn rings (`engine/compression` fault), an engine worn past how she was found; more as she revs and on the overrun | `OilBurn` (host), replicated as `FDIFixView::SmokeOil` |
| Heat haze over the radiator and the stack | Her water past the thermostat's fully open point, full at her boiling point; a little over the stack under heavy load at any temperature | Coolant temperature (`FDIFixView::Temp`), the rack and revs |
| Steam off the radiator | Boiling (over her kind's `boilAt`) | Coolant temperature |

How sooty a kind is (`Sootiness`, 0..1) comes from the year her engine was built (`Data/Exhaust/exhaust.json`
`kinds`, older is blacker; 1955 is fully old, 1992 fully new) and her mass (2 t small, 18 t big), with a trim
per kind. Now: Scout and Wayfarer 0.0, Surveyor 0.4, Ranger and Carrier 0.5, Drover 0.9, Colossus 0.93, Thane 1.0.

### A misfire coughs (10 Dec 2026)

A rough-running engine (air in the fuel, a cold stumble, a dead plug or injector) drops beats from its
voice. The same dropped beat now shows at the stack: `UDIEngineAudio::Feed` rolls the misses for both of
its voices and reports `MissedNow()`, `UDIFixComponent::ExhaustFeed` passes it as `ExhaustIn::Missed`
(with `Rough`), and `UDIExhaustComponent::Feed` calls `Plume::Cough`. The smoke stops for a short gap,
then the next firing kicks out a few thicker, bigger, faster puffs, part way to the grey of unburnt fuel.
No two coughs come closer than `cough.every`, so a very rough engine chuffs rather than pours. The puffs
go through the same arrays to NS_DIExhaust, so no editor change is needed. Numbers: `cough` in
Data/Exhaust/exhaust.json.

## How it is drawn

`UDIExhaustComponent` (made by each truck's `UDIFixComponent`, which feeds it each frame through
`ExhaustFeed`) draws three things, cheap enough for several trucks in view at 60 fps:

1. **The puffs** (`Sim/Exhaust/Plume`): up to 160 from the stack and 24 of radiator steam, leaving with her
   exhaust's push and her own speed, rising while hot (cooling as they go), spreading, drifting on the
   weather's wind (`MPC_Weather` `Wind`, `WindX`, `WindY`) and stirred by a little turbulence. Simulated on the
   CPU and drawn by the **Niagara GPU system `/Game/Exhaust/NS_DIExhaust`** (attached to the truck): each frame
   the puffs go to it in float4 arrays (`User.Puffs`, `PuffLook`, `PuffMore`, `PuffVel`, offsets from
   `User.Origin`) and its `Puffs` emitter draws each puff as **five curls**: young ones strung out along the
   puff's way as a thin hot jet from the pipe mouth, older ones orbiting the way and spreading, so the plume
   stretches and curls into wisps and thins as it rises, never a ball. A second emitter, `Wisps`, sheds its own
   GPU particles off the stack (rate and look from her smoke) that drag toward the wind and her motion, swirl
   as they rise, grow and fade, and stop under a roof. All wear `/Game/Exhaust/M_DIExhaustSmokeFx`: lit
   translucency with the sun's direction per pixel (so soot reads black in sunlight), a soft body eaten away
   by three octaves of churning noise turned by each particle's seed, thin wispy edges, depth fade. Thick and
   dark on a cold start and under load; nearly clear at a warm idle (the opacity comes from `Look`).
   Without the Niagara system (not built or not cooked) the old instanced sprites (`M_DIExhaustSmoke`) stand
   in, never the engine's checker-board.
2. **The plume's body**, only where the Niagara system isn't there (or `di.ExhaustFog 1`): the volumetric fog is
   worked out in cells 16 to 32 pixels across at 4K, too coarse for a cloud a few steps off, and it
   takes on any squares in the fog's lighting (Docs/Lighting.md). The older puffs gathered (`Plume::Gather`) into up to 4 **Local Fog Volumes** (and 1
   for steam). These are the engine's own volumetric fog, so the sun lights the smoke through, shadows fall
   through it, the sky light and the weather's height fog mix with it, and standing in the smoke looks right.
   Each volume's radial extinction comes from the puffs' thickness and spread, its albedo from their colour,
   forward scattering 0.55 (bright edges with the sun behind). Set by property name, so the code builds
   whatever the component's setters are called; the log says how big a volume is at scale 1.
3. **Heat haze**: the system's `Haze` emitter, four rising blobs over the stack and four over the radiator
   cap, turned to the camera, wearing `/Game/Exhaust/M_DIHeatHazeFx` (refraction only: pixel normal offset
   from rising noise, nothing drawn of its own). None when there is no haze.

Level of detail: every puff within 40 m of the camera, down to a quarter by 150 m, none past 300 m; the fog
volumes only within 60 m (the volumetric fog's own range); the haze fades out between 30 and 60 m.

The puffs stay simulated on the CPU (deterministic, tested in SimTest); Niagara only draws them, so the
look and the tests agree. The systems are built by script with nobody at the editor:
`Fx/DIFxNiagaraBuilder` (editor only, a general copy of the weather's builder) writes each emitter's spawn
and update from `Tools/exhaust/niagara_exhaust.hlsl`. Heterogeneous Volumes were left out: they cost several
ms per plume and the 60 fps floor comes first.

## 0.3.0: why the smoke was balls with the checker-board

The first version drew each puff as a sphere, and its material's noise read the world position. A large-world
position is a double in a Custom node and doesn't compile there, so in 0.3.0 the puffs fell back to the engine's
default checker material, as grey checked balls (and `/Game/Exhaust` was briefly missing from the cook list
too, fixed in #126). Now the noise uses only the sprite's UV, the time and the puff's seed (checked by compiling
the HLSL with glslang), the puffs are camera-facing sprites, and a puff without its own compiled material is
never drawn.

## Files

| File | What |
|---|---|
| `Sim/Exhaust/Exhaust.h/.cpp` | `LookSpec` (the numbers), `ExhaustIn` (her state), `Look` (what is drawn: colour, opacity, rate, size, life, push, heat, haze, steam), `Sootiness`, `OilBurn` |
| `Sim/Exhaust/Plume.h/.cpp` | `Plume`: the puffs stepped, `Gather` into fog volumes |
| `Exhaust/DIExhaustComponent` | Draws one truck's smoke, steam and haze; `SetPreview` for the check |
| `Exhaust/DIExhaustTest` | The hands-off check (`-DIExhaustTest`), spawned by `UDIExhaustSubsystem` |
| `Data/Exhaust/exhaust.json` | Colours, years, masses, puff numbers, mist and haze thresholds, each kind's year and soot trim |
| `Fx/DIFxNiagaraBuilder` | Editor only: builds `NS_DIExhaust` and the mud's `NS_DIMudFling` from HLSL |
| `Tools/exhaust/niagara_exhaust.hlsl` | The Niagara emitters' code: puffs as curls, wisps, haze |
| `Tools/ue_build_exhaust.py` | Builds `/Game/Exhaust/M_DIExhaustSmoke`, `M_DIHeatHaze`, their `Fx` versions and `NS_DIExhaust`; ends `[DeadIron] exhaust assets PASS` |
| `Tools/exhaust_test.ps1` | Runs the check on the PC |

The Fix area's `FDIFixView` carries `SmokeWhite`, `SmokeBlack` and `SmokeOil` (0..1, to 1/50) and `Temp`; the
old `DIStackSmoke` (grey spheres) is gone. `/Game/Fix/M_StackSmoke` is no longer used.

## Tests

- **SimTest** (`SimTest/Exhaust`, CI on every pull request), on the real truck sim and engine model: every
  kind named in the data; big old kinds far sootier than small new ones; a warm Colossus picking up under
  full throttle smokes black and thick, a Scout far lighter; a Wayfarer started from cold smokes pale grey (not
  blue) and far less once warm; a sound engine burns no oil, worn rings do (more on the overrun, none dry or
  stopped) and their smoke is bluish; no haze at 80 C, haze over radiator and stack at 100 C, full haze and
  steam boiling, the radiator still shimmering after she stops; the plume rises, drifts downwind, never
  passes its cap, is the same for a seed, clears when she stops, thins far away, and gathers into at most
  three sane fog volumes.
- **On the PC**, in the editor or **the packaged game** (`Tools/exhaust_test.ps1 -Editor ...` or `-Game <exe>`,
  estate by default, after `ue_build_exhaust.py`): a Ranger is stood in front of the player; `exhaust:material`
  needs her puffs drawn with `M_DIExhaustSmoke`, compiled (never the checker-board); `exhaust:niagara` needs
  them drawn by `NS_DIExhaust`; then a camera by her stack; `exhaust:black`, `exhaust:grey`, `exhaust:blue`, `exhaust:hot` each need puffs
  (lit fog volumes too without `NS_DIExhaust`) and the right colour (haze and steam for hot), with a screenshot each
  (`Saved/Screenshots/exhaust_<look>.png`); then a close camera 2.5 m off her side, level with the pipe:
  `exhaust:idle` (warm idle, opacity 0.3 at most: nearly clear), `exhaust:revving` and `exhaust:driving` (a
  wind past her as she moves) each need at least 10 puffs and opacity 0.15 or more; `exhaust:perf` (VSync off, uncapped) needs 58 fps or better (as the mud's check: a frame held to a 60 Hz screen reads 59.x) with black smoke at
  2560x1440 and the smoke to cost under 2 ms a frame against none. Ends `EXHAUST TEST: PASS`.

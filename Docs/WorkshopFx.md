# Workshop effects in Niagara

Plan (8 Dec 2026, thread "Rebuild workshop effects in Niagara"):
<https://claude.ai/artifact/4PhqgkE3SU1brXcBJ8V47K>. Best approach is the default; cheaper routes are listed
there and none is taken.

The workshop effects are hand-authored Niagara systems, made in the Unreal editor on Si-Beast and kept in
`Content/Authored/Niagara/Workshop` (`/Game/Authored/Niagara/Workshop`, Git LFS; rules in `Docs/Authoring.md`):

| System | Effect | Fed by |
|---|---|---|
| `NS_DIBlast` | Sandblasting: grit, rust dust, the cloud, dust settling | `Jet/DIJetFxNiagara.cpp` (from `Workshop/DISprayFx`) |
| `NS_DIPaintSpray` | Primer and paint: atomised fan, overspray mist | same |
| `NS_DIOilSpray` | The penetrating oil can's straw jet | same (from `Kit/DIOilSquirt`) |
| `NS_DIWeld` | Blue-white arc (`M_DIWeldArc`, in nits), sparks, spatter, fume, pool glow, spark lights | `Weld/DIWeldFx` (on `ADIWelder`) |
| `NS_DIDrip` | Leak beads, drops, splashes, puddles (decals) | `Leak/DILeakSubsystem` (`DrawDrops`, `DrawPuddles`) |
| `NS_DIWheelSpray` | Water off wheels, bow waves, plunges, mist, drips after | `Water/DIWaterSpray` |
| `NS_DISandDust` | Sanding body filler: fine pale dust off the pad's edge, hanging, settling (14 Dec 2026, thread "Make welding freeform and realistic") | `Workshop/DIWorkshopHands` (`TickDust`) |
| `NS_DIWasher` | The pressure washer: a fast flat fan of water, atomising, smashing into sheets and spray that bounce and run off what it meets, mist (16 Dec 2026, thread "Make the pressure washer spray powerful") | `Washer/ADIPressureWasher` (`DrawJet`) |

Not here: rain, snow, exhaust, flung mud and shed air (`Docs/Weather.md`,
`Docs/Exhaust.md`, `Docs/Mud.md`). No wreck burns in the game, so there is no wreck smoke (the person, 8 Dec).

## How the game and the systems share the work

- **The game decides what happens**: what a tool covers and when it auto-completes (blasting, priming and painting at 90% since the 0.13.0 playtest; `Workshop/`), what hits
  pile up (`Sim/Jet`, still stepped for that and the tests), when a leak lets a drop go and where puddles
  lie (`Sim/Leak`, replicated), what water a wheel throws (`Sim/Water/Spray`, which rings the ripples).
- **Niagara decides how it looks**: it simulates every particle on the GPU, collides it with the real
  scene (depth buffer, distance fields), and draws it.
- **The contract** between them is each system's user parameters, listed in `Fx/DIAuthoredFx.cpp`
  (`Contracts()`), which is the source of truth; the table below copies it. `-DIWorkFxCheck` fails a system
  that lacks one or has the wrong type.
- **No fallback**: a missing system is an error in the log (`[DeadIron] fx: the authored Niagara system ...
  is missing`) and in its test; nothing older stands in.

### Jets: `NS_DIBlast`, `NS_DIPaintSpray`, `NS_DIOilSpray`

| User parameter | Type | What |
|---|---|---|
| Nozzle | Position | the nozzle's tip (world, cm) |
| Aim | Vector | the way it points (unit) |
| Firing | float | the trigger 0..1 (eases in at 8/s, out at 5/s); 0 = nothing new comes out |
| Rate | float | particles a second at full trigger (`JetTuning::Rate`): scale up for detail, keep the ratio |
| Speed | float | cm/s out of the nozzle (`JetTuning::Speed`) |
| Cone | float | half angle, radians (`JetTuning::Cone`) |
| Reach | float | cm a particle flies when it meets nothing |
| Hit | float | 1 when the jet meets a surface within reach |
| HitAt | Position | where the jet's middle meets the surface |
| HitNormal | Vector | that surface's normal |
| FloorZ | float | the floor's height under the jet (world z, cm) |
| Colour | Linear Color | blast: what comes off; paint/primer: the paint; oil: the oil |

The component lingers after the trigger (blast 10 s, others 5 s) and the jet actor stays 6 s more, so the
cloud hangs and settles before it goes.

### `NS_DIWeld`

| User parameter | Type | What |
|---|---|---|
| Arc | Position | where the arc meets the metal |
| Normal | Vector | the metal's normal there |
| Torch | Vector | the way the torch points, tip to arc |
| Arcing | float | 1 while struck (0.4 s after each run), else 0 |
| Heat | float | 0..1, rises over 3 s of welding, falls over 6 s |
| FloorZ | float | the floor under the arc (world z, cm) |

The arc's main light stays the welder's `Glare` point light (lit and shadowed by the lighting work); the
system adds the sparks' own small lights.

### `NS_DIDrip`

| User parameter | Type | What |
|---|---|---|
| Beads, BeadAt, BeadLook | int, Array Float4 x2 | beads hanging now: xyz cm + radius cm; rgb + fluid (0 oil, 1 coolant, 2 fuel, 3 water) |
| Born, BornAt, BornVel, BornLook | int, Array Float4 x3 | drops let go this frame: xyz + radius; velocity cm/s + ground z; rgb + fluid |
| Puddles, PuddleAt, PuddleShape, PuddleLook | int, Array Float4 x3 | every puddle: middle + radius cm; ground normal + outline seed; rgb + fluid |
| FluidFinish | Array Float4 | per fluid (4): opacity, roughness, oil sheen, clear |

Puddle arrays change only when the host sends new puddles; the counts stay set between.

### `NS_DIWheelSpray`

| User parameter | Type | What |
|---|---|---|
| Born, BornAt, BornVel | int, Array Float4 x2 | drops thrown this frame: xyz cm + size cm; velocity cm/s + life s |
| BornWater | Array Float | the water's surface under each new drop (world z, cm): it splashes back there |
| Mist, MistAt, MistVel | int, Array Float4 x2 | mist puffs started this frame: xyz + strength 0..1; velocity + life s |

### `NS_DISandDust`

The person (0.16.0): "The sander should change the colour of the filled parts and there should be lots of dust
created". Lingers 6 s after the sander stops (`Wake`).

| User parameter | Type | What |
|---|---|---|
| At | Position | where the sander's pad meets the panel (world, cm) |
| Normal | Vec3 | the panel's normal there: the pad spins in that plane |
| Sanding | float | 1 while the sander runs on filler, else 0 (nothing new; the air's dust hangs and settles) |
| Colour | Linear Color | the dust's colour: the sanded filler's (0.64, 0.62, 0.57) |
| FloorZ | float | the floor under the pad (world z, cm): the dust settles there |

### `NS_DIWasher`

The jets' parameters above (Colour: the water's colour where it bounces off, clear, browned by the mud it is
knocking off there; Cone: the fan's half thickness), and two of the fan tip's own:

| User parameter | Type | What |
|---|---|---|
| Fan | float | the fan's half angle in its plane, radians (a 25 degree tip: 0.218) |
| FanAxis | Vector | the way the fan spreads (unit, square to Aim): across the lance |

Fed 120 m/s, 60,000 drops a second at full trigger, reach 4 m (`ADIPressureWasher::JetLook`). It lingers 5 s after
the trigger. The scrubbing is still `NS_DIMudFling`'s own drops (`UDIMudSubsystem::JetWater`), unseen; this
system only draws the water.

## How they are built (14 Dec 2026)

The systems are assets: open them in the Niagara editor to change them. They were put together in the editor
through Epic's own Niagara toolset (the `NiagaraToolsets` plugin, switched on for that editor only with
`-EnablePlugins=ToolsetRegistry,NiagaraToolsets`), not by a builder in this repository, so nothing here can
write over them. `Tools/workfx/niagara_workfx.hlsl` keeps the code of the shared modules.

- **Shared modules** (`Workshop/Modules`): `JetSpawn` and `JetUpdate` fly paint and oil;
  `CloudSpawn` and `CloudUpdate` the dust and mist they raise. Change one and both jets change (the blast has its own: below).
- **Simulation**: on the GPU, except the weld's lights and the puddles, which are CPU emitters because
  Niagara draws lights and decals only from those. Puddles are 256 decals kept alive; unused ones are hidden.
- **Arrays** are read with Niagara's own "select from array" inputs at `ExecIndex()`, which counts from 0
  in each frame's spawn batch, so new particle n takes entry n. A drop's splash and a wheel drop's ring are
  born with it and stay hidden until it lands: the flight is exact, so the landing is known at birth.
- **Puddle look** (`M_DIPuddle`): the decal colour's alpha carries three values: the fraction is the
  opacity, the units are the roughness in hundredths, the hundreds the oil sheen in tenths. `DecalFade` can't
  carry them: Niagara turns it into a time, which drifts with the frame rate.
- **Effect Types**: `ET_DIWorkshop` may spawn less at lower Effects settings. `ET_DIWorkshopExact` (drips,
  wheel spray) never does, as the game says exactly how many. Neither culls by distance: the game keeps
  these components at the world's origin and moves only their bounds, so a distance cull would hide them
  anywhere far from it.
- **Judge them from where the player stands**, in the shed's shade, not on a bright stand close up: grains
  under about 1 mm are smaller than a pixel from 2 m.
- **In an editor level** (not in play), setting an array from a script restarts the system every time, so
  its particles vanish. Set the arrays once and change only the counts. The game is not affected.
- **An HLSL expression as a Spawn Rate** leaves a system freshly built by script that compiles clean and never starts.
  Use a `Multiply Float` input instead (`NS_DISandDust` does). Rebuilding a system in place can do the same: build it
  under a new name, then copy it to its own.
- **The effects check passes a system that draws nothing** (it looks at the contract and the frame time), so look at
  its picture every time.

### The blast's air (`NS_DIBlast`, reworked 14 Dec 2026)

The person, 0.16.0: "the sandblaster needs finer particles - like dust particles, it should feel like a blast of
air at high speed with a tiny particle in the spray. There should be more dust and more of a sense that the wind
from our tool is blowing the dust in the direction of the wind." The blast no longer uses the shared `Jet...` and
`Cloud...` modules (paint and oil still do): its five GPU emitters are Set Parameters modules written in the stack.

| Emitter | What |
|---|---|
| `Grit` | the stream: hundreds of thousands of grains a second, under 1 mm, each flown along its own line and done at the surface (it crosses the gap within a frame, so nothing is simulated step by step) |
| `Spent` | grit thrown back off the surface, slowed and carried off by the air |
| `Motes` | specks of dust, the tiny particles that show which way the air goes |
| `Stream` | dusty air in the jet and tearing off along the surface, drawn out along its flow, gone in under a second |
| `Dust` | the cloud: driven while the wind has it, then it slows, hangs and sinks |

`Spent`, `Motes`, `Stream` and `Dust` all ride the same wind, worked out at each particle every frame
(`Particles.DIWind`, from `Particles.DIJ`: distance down the jet, off its axis, off the surface, along it from the hit):

- **Down the jet**: along `Aim` from `Nozzle`, fastest on the axis, spreading and slowing with distance, with slower
  air drawn along round it.
- **Along the surface**: past `HitAt` it turns along the surface (`HitNormal`), outwards from the hit and mostly the
  way the tool points, fading with distance and with height off the surface.
- Both scale with `Firing`, so when the trigger is let go the wind stops and the dust hangs.

A particle takes up the wind quickly where it is strong and drifts with a slow swirl where it isn't.

### The sander's dust, as built

Three GPU emitters, all born round the pad's edge and thrown off the way it spins: `Motes` (fine specks), `Edge` (the
thin sheet tearing off along the panel) and `Dust` (the cloud, 4 to 7 s). The pad's own air (`Particles.DIWind`) carries
them round and out along the panel and dies away within a few hand's breadths; past it the dust rises a little, swirls,
hangs and sinks to `FloorZ`. It wears the blast's `MI_DIBlastAir` and `MI_DIBlastDust`.

### The pressure washer (`NS_DIWasher`, built 16 Dec 2026)

The person, 0.17.0 (16 Dec 2026, with pictures of a thin white line on a rusty Scout): "water from power washer is
far too puny - it needs be high velocity water spray, mist and bouncing off surfaces - really take advantage of
niagara to get a great effect like you have with sand blasting. Also the fps dropped a lot when i used it".
It replaces the rain thread's scripted `/Game/Weather/NS_DIWasherJet` (built from code; its builder is gone).
Build it as the blast was: GPU emitters, the jet's air worked out per particle (`Particles.DIWind`, as the
blast's), Niagara's own GPU collision against the depth buffer for what bounces, Effect Type `ET_DIWorkshop`.

| Emitter | What | Alive at once (about) |
|---|---|---|
| `Fan` | the jet itself: a flat fan from the nozzle, `Fan` wide in `FanAxis`'s plane, `Cone` thick; each drop flown along its own line at `Speed` and done at the surface (it crosses in 2 or 3 frames, so it's spawned spread along its first frame's flight, as the blast's grit). Thin, bright velocity-aligned streaks, smooth and glassy for the first 20 cm, ragged and fraying further out, opacity falling as it spreads. | 2,000 |
| `Atomise` | fine drops torn off the fan's edges and its far half, slowed hard by the air (tiny drops: gone from 100 m/s to drifting in a tenth of a second), carried along by the jet's air, then hanging and falling as a fine rain | 8,000 |
| `Sheet` | where the fan meets: the water smashed flat and thrown out along the surface (its plane from `HitNormal`), mostly on the way the jet leans, hugging it (0.5 to 3 cm off), at a third of `Speed` falling fast, breaking into drops at its ragged edge 10 to 40 cm out. In `Colour` | 3,000 |
| `Bounce` | drops thrown back off the surface, round the jet's mirror and in a crown, 5 to 25 m/s, with GPU depth-buffer collision (restitution 0.2 to 0.35, friction 0.5): they hit nearby panels, the floor, the player's side, bounce once or twice and die. In `Colour` | 5,000 |
| `Run` | water running down the face from the hit, in rivulets, dripping off the lowest edge to `FloorZ` | 1,000 |
| `Mist` | a Niagara Fluids flipbook (as the blast's cloud; `M_DIWorkSmoke` tinted white-grey), billowing out of the hit along the surface on the jet's air, a faint cone of it along the fan, rising a little, hanging 3 to 5 s and drifting down. Light enough to see the work through (0.8.0: "too much spray, I couldn't see what I was doing") | 150 |

- **Water, not glass**: lit translucent, per-vertex (volume) lighting, with a fresnel highlight that catches the
  shed's lamps and the sun. No refraction and no per-pixel forward shading on the particles: the old jet's
  `M_DIRainDrop` did both on thousands of overlapping sprites a metre from the eye, the likeliest cause of the
  0.17.0 frame drop (measured by `-DIWashTest`'s cost step).
- **Near the eye**: the lance's tip is 70 cm from the eye. Every emitter fades particles within 30 cm of the
  camera and draws none larger than a few cm there: overdraw at the screen is what costs.
- **Scale with Effects**: `ET_DIWorkshop` may halve `Rate` at lower Effects settings.
- **Budget**: 1.5 ms at 1440p from the player's view (`-DIWorkFxCheck` case `wash`); washing a muddy truck in
  all (this system, the scrubbing drops, her coat read back) at most 3.5 ms (`-DIWashTest` step `wash:cost`).
- **Judge it from the player's view** (`workfx_wash.png`, and in game), next to a real pressure washer clip.
- **As built** (Si-Beast copy B, NiagaraToolsets): the six emitters above with water `M_DIWater` (volume-lit
  translucent, fresnel rim, no refraction, fades within 38 cm of the eye) and mist `M_DIWasherMist` (from
  `M_DIWorkSmoke`, same near fade). Measured 16 Dec: washing costs about 0.5 ms of GPU a frame in all
  (`wash:cost`, 3 interleaved rounds), most of it the water. The fan seen edge-on (the effects check's side view)
  still shows a modest splash.

## The editor brief (what each should look like)

Jet numbers (rate, speed, cone, reach) reach the systems as user parameters from `Sim/Jet JetTuning`, so
retuning there (as PR 578 did for the blaster: more air, more paint and rust dust, the jet straight to the
reticle) carries through. Match the washer's look where it helps: `NS_DIWasherJet` in `/Game/Weather`.

Every system: GPU simulation, lit translucent or opaque materials (never constant emissive tuned by eye,
except glowing metal in physical nits), soft edges against surfaces (depth fade), a Niagara Effect Type
with a GPU budget and scalability tied to Graphics > Effects, fixed bounds sized to the effect.
Smoke, dust, mist and steam use flipbooks baked from Niagara Fluids simulations in the editor (Niagara
Baker, with motion vectors for smooth blending), kept under `Content/Authored/Niagara/Workshop/Textures`.

- **Blast** (reference: the person's Reshine clip, `/mnt/project-files/Reshine 2026.12.01 - 17.44.03.01.mp4`,
  and `blast-look/compare-b21`): a tight fast stream of fine grit streaks (motion-stretched), a soft cone of
  air-borne grit, ricochet off the real part with low restitution, rust-brown dust driven out along the
  surface from the hit ring, billowing and hanging for several seconds, pushed by the stream where it passes,
  settling as fine dust on the floor. Dust colour follows `Colour`.
- **Paint and primer**: a fan of very fine atomised droplets in `Colour`, most landing and vanishing (they
  are the paint), a little bounce-back overspray mist drifting off and falling slowly, a faint haze in the
  light. No visible blobs.
- **Oil can**: a thin wet amber stream from the straw that droops with distance, breaks into droplets,
  beads and runs where it lands, a faint mist.
- **Weld** (MIG): sparks white-hot leaving the pool, cooling through yellow and orange to dull red
  (blackbody, physical brightness), bouncing off the plate and floor and splitting, a few bigger spatter
  balls that stick and glow, then go dark; a thin grey fume rising and curling; a hot orange pool glow that
  grows with `Heat`; small lights on the brightest sparks.
- **Drips**: a bead that swells and necks before letting go, drops that stretch as they fall, a small crown
  and spots where they land, puddles as decals that spread with radius, darken and wet the ground, with a
  thin-film rainbow on oil and fuel (`FluidFinish.z`) and clear tint for coolant.
- **Sanding dust** (a 150 mm air DA sander on body filler): LOTS of very fine pale dust in `Colour`, thrown
  out tangentially round the pad's rim in a spinning ring along the panel (`Normal`), lifting off as a soft
  low cloud that grows and hangs in the air for several seconds, drifting, then sinking and settling on
  `FloorZ` as a faint film. A few coarser grains drop straight down. Lit, soft (depth fade), from a Niagara
  Fluids flipbook like the blast cloud's (reuse `M_DIWorkSmoke` where it fits). Budget 1.0 ms.
- **Wheel spray**: drops lit and glinting, clustering into sheets and fans off the tread, a white breaking
  crest on bow waves, crowns on plunges, splashes and ring spawns where drops fall back at `BornWater`,
  drifting mist. Reuse the rain thread's splash look (`NS_DIRainSplash`, `M_DIRainDrop`) where it fits.

## Tests

- `Tools/workfx_test.ps1` (`-DIWorkFxCheck`, `Fx/DIWorkFxCheck`): `workfx:contract:<NS>` for each system,
  then each effect shown against a Ranger's side and filmed (`Saved/Screenshots/workfx_<name>.png`), passing
  at 58 fps or better and under its cost (blast 1.5 ms, others 1.0 ms) against the same view timed empty
  just before. Run it with nothing else busy on the PC: another editor swings the frame time by far more than
  an effect costs. In `Tools/release/tests.json`.
- `Tools/leak_test.ps1`: `leak:look` now passes only when `NS_DIDrip` is there and keeps to its contract;
  `leak:look:pool` when the diesel pool is among its puddles.
- The blaster, wash, weld and water tests keep their own checks; the jets' streak and puff counts come from
  `Sim/Jet`.

The pictures are judged on screen beside their references before the PR merges (Docs/Authoring.md rule 7).

## Measured cost (14 Dec 2026)

The effects check on the Estate at 2560x1440, nothing else running: blast 0.33 ms, paint 0.42, oil 0.52,
weld 0.47, drip 0.51, spray 0.80 (budgets: blast 1.5, the others 1.0). The check still fails its 58 fps
line: the same views with no effect shown run at 51 to 57 fps.

After the blast's rework and with the sander's dust, from the GPU's own timings (`-csvGpuStats`, `r.GPUCsvStatsEnabled 1`,
`csvprofile start`) in the same check: blast 0.9 ms at its thickest, after 5 s; sander's dust 0.65 ms after 5 s and still
thickening. Read these rather than the check's frame times: in the shed the CPU takes about 15.5 ms a frame and the GPU
9.4, so the frame time hides what an effect costs the GPU.

Additive materials must be given their brightness in nits (the game's light is physical): a value that looks
right in a level lit the old way is black in the shed.

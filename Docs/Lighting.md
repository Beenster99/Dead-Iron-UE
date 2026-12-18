# Lighting (photoreal pass, plan stage Q2)

Owner: the "Make the lighting photoreal" thread (8 Dec 2026). The plan: "Dead Iron UE: best first policy and
quality plan", stage Q2: headlamps, work lights, shed and night scenes at a photoreal, AAA standard. Related:
`Docs/Weather.md` (the sky), `Docs/Lights.md` (the work lights), `Docs/Shed.md` (the roof lamps).

**Best approach chosen:** physically based light end to end (real lux, candela and nits, Unreal's physical
exposure), real photometry (IES profiles) on every lamp, MegaLights ray-traced shadows on every lamp, Lumen
hardware ray tracing with hit-lit reflections, physically lit fog. Nothing here is a stand-in for an Unreal
system. Cheaper options, offered not taken: surface-cache reflections at Epic (about 1 to 2 ms back), MegaLights
off (lamps without shadows), a coarser volumetric fog grid (Settings already offers Low).

## Physical units

Before Q2 the sun was 4,700 lux (a sixteenth to a twenty-fifth of the real one) while every lamp was in real
lumens and the moon was about 20 times too bright: lamps were far too strong by day and the night was a
grey, lit-up dusk. Now:

| What | Value | Where |
|---|---|---|
| Sun, above the air | 120,000 lux (about 100,000 on the ground at a summer noon after Unreal's atmosphere) | `Data/Sky/sky_looks.json` `physical.sun_lux` |
| Full moon, high, on the ground | 0.25 lux | `physical.moon_full_lux` |
| The eye (exposure) | ONE model since the lighting plan's L1 (17 Dec 2026): see "One exposure model" below | `physical.ev_range`, `exposure_curve`, `adapt_*`, `local_*`, `meter_*` |
| White balance at night | 4,300 K (6,500 by day): the eye takes the 3,200 K headlamps and 4,300 K shed lamps for near white; at 6,500 the grass went mustard and lit rain mist brown (0.16.0) | `physical.night_white_k` (`di.NightWhite` live) |
| Star dome glows at night | their old nits times 0.045 for the darker camera; by day they rise with the sun | `physical.night_sky_scale` |

The sky light is captured from the sky atmosphere in real time, so it follows the sun. The far height fog is lit
as the volumetric fog is (`r.SupportExpFogMatchesVolumetricFog`), not painted with an inscatter colour.
Everything is read at start: change `sky_looks.json`, restart, no recompile.

## Lamps

Every lamp is a real light fitting (`Data/Lights/photometry.json`, hand-edited). `Tools/lights/make_ies.py`
writes each fitting's IES photometric file (`Data/Lights/IES/<id>.ies`, LM-63-2002, plus `index.json` with each
peak candela and spread) from its beam model, scaled to its rated lumens, and holds it to regulation or
data-sheet test points (CI: `.github/workflows/lights.yml`). `Tools/lights/ue_import_ies.py` (builder
`light_profiles`) imports them through Unreal's IES importer as `/Game/Lights/IES/IES_<id>`.
`Lights/DILightProfiles` puts the profile on a light with "use IES brightness" (real candela), its colour
temperature, size (soft shadows), reach, its ray-traced shadow and its light in the volumetric fog.

| Fitting | Used by | Peak | Basis |
|---|---|---|---|
| `sealed_beam_dipped` | every truck's headlamps | 12,800 cd, cut-off at 0.57 degrees down, kicked up 15 degrees to the left kerb | ECE R1/R20 class B points, mirrored for British roads |
| `sealed_beam_main` | (no main beam switch yet) | 28,900 cd | SAE J579 / ECE R1 |
| `driving_spot`, `fog_lamp`, `work_flood` | truck upgrade lamps, by their cone | 134,000 / 6,700 / 1,200 cd | ECE R112/R113, R19, R23 |
| `led_flood`, `led_bar` | the tripod light's two heads, the under-light | 1,200 / 780 cd | 30 W LED flood and opal LED bar data sheets |
| `dome_pendant` | the shed's six roof lamps (12,500 lm each) | 7,400 cd | aluminium high-bay reflector |
| `fluorescent_batten`, `area_flood` | better-lamps tubes, yard floodlights | 1,700 / 24,100 cd | open twin batten, asymmetric area flood |
| `bulkhead`, `cab_festoon`, `torch` | the pit lamps, the cab lamp, the hand torch | 112 / 32 / 1,100 cd | opal bulkhead, festoon, ANSI FL1 wide-beam torch (26 degree beam since 0.16.0: the 10 degree spot was too narrow) |

A profile's 0 degree vertical angle is the light's own direction (Unreal's `IESLightProfile.ush`). A dipped
beam is stored turned 8 degrees down (`aimDown`) so its cut-off isn't on the axis; the game turns the light
to match (`DILightProfiles::Turn`). `photometry.json` `ue.rollDeg` and `ue.mirror` fix the profile's roll and
handedness for every fitting at once if Unreal's horizontal angle turns out to run another way: Unreal's C angle (read on Si-Beast, 8 Dec): 0 the light's left, 90 down, 180 right, 270 up;
`make_ies.py` writes to that (before, every profile was turned 180 degrees: the dipped beam's pool fell at the
bonnet). Seen on Si-Beast after the fix (8 Dec): an even pool ahead to the far bank, a crisp flat cut-off, the lit band higher on the left.

Glass, rain and smoke take the lamps' light from MegaLights' coarse volume round the camera (the translucency
lighting volume). Its frame to frame history is off (`r.MegaLights.TranslucencyVolume.Temporal=0`,
`Config/DefaultEngine.ini`): it trails behind a moving lamp, and a truck drove her glass on into her own headlamps'
trail, every pane solid white at speed. Vehicle glass is out of Lumen's
front layer (cost) and reflects the sky, not Lumen's translucency probes (`r.Lumen.TranslucencyReflections.RadianceCache=0`):
they stand in a coarse grid in the world, and patches of a moving windscreen flashed white as it passed from one to the
next. `-DIRainDrive` with `-DIRainDriveWatch` pictures the windscreen four times a second to see it. The fog's own cells are each lit by themselves
(`r.MegaLights.Volume.DownsampleMode=0`): at half resolution lamplit fog broke into dark squares as she moved.

Lit lenses and bulbs are drawn in nits (`lensNits`): a headlamp's lens 30,000, a tail lamp 1,500 and a brake
lamp 7,000 behind red glass (`Vehicle/DITruckLamps.h`; `Tools/vehicle_look/bare.hlsl` draws `Colour x Lit`),
the shed's pendant bulbs 80,000, the battens' tubes 12,000 (`Shed/DIShedLights`), the cab lamp 4,000, the work
lights' LED panels their fitting's (the tripod's flood 90,000, the under-light's bar 15,000; `M_DIWorkLens`, in
nits since 0.13.0: before, 7 times the screen's white, which never glared).

## Glare and lens flare

Every bright light gets a star glare (0.13.0 playtest: "this effect is for all lights"): Unreal's convolution
bloom (FFT) with our own kernel, so it works on the picture and needs nothing per light. A lamp lens, a bulb,
the sun or a glint on wet paint glares in proportion to how far over the scene it is.

- `Data/Lights/glare.json` `kernel`: what `Tools/lights/make_glare.py` draws into
  `Data/Lights/Glare/glare_kernel.exr` (linear half-float, written without an EXR library): a soft halo and veil,
  a long thin horizontal streak (an anamorphic lens's, a touch blue), a vertical spike, two shorter diagonals, a
  short bright cross and 28 faint diffraction rays with red at their tips. `spread` is all the spread light
  against the centre pixel (0.2: a real lens keeps most of a lamp's light in its image, so a lit wall doesn't
  go soft). `ghost`: the lens flare's six-sided ring (`flare_ghost.exr`). CI: `make_glare.py --check`.
- `Tools/lights/ue_import_glare.py` (builder `glare`) imports both as `/Game/Lights/Glare/T_DIGlareKernel` and
  `T_DIFlareGhost`: linear, HDR, no mips, never streamed.
- `Lights/DIGlare` puts them on the level's post-process volume (`ADISky`, and `FDISettings::Apply` on every
  volume) from `glare.json` `ue` and `flare`, read each time the settings apply: no rebuild to tune. `boost_*`
  are Unreal's convolution pre-filter: pixels over `boost_from` (after exposure) spread up to `boost_times` more,
  so lamps glare and lit surfaces don't.
- Settings, Post-processing: "Light glare" (off: Unreal's plain bloom) and "Lens flares" (the ghost rings). The
  Bloom slider scales both, squared below 1 (0.5 spreads a quarter: the eye reads glare by its log, so a
  straight half barely showed). Without the kernel imported the log says so once and the bloom is Unreal's own;
  `worklight_test` fails "glare" then, or if a lit work light's lens is under 5,000 nits.
- Cheaper options not taken: Unreal's plain bloom (a round glow, no spikes or streak), or a camera-facing star
  sprite on each lamp (per light, misses the sun and glints, and pops at edges). The convolution costs about
  1 ms at 4K on an RTX card (`buffer_scale` 0.5 halves it).

## Shadows, reflections, fog

* **MegaLights** (`r.MegaLights.EnableForProject=1`, production-ready in 5.8): every lamp casts a ray-traced soft
  shadow (both headlamps, every work light, the shed's pendants, the battens and floods, the torch, the cab
  lamp) and lights the volumetric fog shadowed, at a fixed cost however many are lit. Settings: on from Shadows
  High up (`r.MegaLights.Allowed`).
* **Reflections**: Lumen hardware ray tracing with hit lighting (`r.Lumen.HardwareRayTracing.LightingMode=2`)
  from Reflections Epic up; translucent front layers (glass, windscreens) get Lumen reflections too.
* **Trees in the ray-traced scene**: tree chunks within `di.TreeTraced` (250 m) of the camera are in Lumen's
  ray-traced scene and distance fields, so wet tracks mirror the trees beside them, woods darken what's
  under them, and lamps cast tree shadows; further ones stay out (two million trees).
* **Beams**: lamps scatter into the volumetric fog (scattering 1, shadowed), so headlamps and work lights show
  beams in mist, rain and fog. The work lights' drawn beam cones are only shown when a player turns volumetric
  fog off. Volumetric fog High is now 4 px cells, 128 slices.

## Lumen quality by tier (lighting plan L2, 17 Dec 2026)

On top of Unreal's own scalability, `Data/Lights/quality.json` gives each global illumination level a tier
(`Lights/DILumenQuality`): the post-process volume's Lumen figures (`ppv`: scene lighting quality and detail, final
gather quality, reflection quality, how far Lumen traces and sees, how fast it updates, and the roughest surface
that still gets traced reflections) and a few console variables (`cvars`). ADISky puts the volume's figures on each
frame; the settings put the console variables on when they're applied. Levels without a tier, and keys a tier
leaves out, stay as Unreal has them. The file is read each time the settings are applied, so tuning needs no
rebuild. A console variable the engine doesn't have is logged once (`lumen quality: no console variable`) and
skipped.

- Epic (3): a little above Unreal's: final gather 1.25 (less noise in shaded grass).
- Cinematic (4), the top tier for an RTX 4090: scene lighting, final gather and reflections at 1.5, updates 1.5 times
  as fast (the walk into the shed and the sun through cloud), a 12-ray virtual
  shadow map sun, hardware ray traced short-range shadowing and contact shadows. (The first try, everything at 2 out
  to 400 m with 16-ray sun and lamp shadows, ran at 5.6-17 fps at 4K: GPU 50-160 ms, the render thread as slow.)

Measured 18 Dec (Si-Beast, Epic, DLSS-RR, 4K window): 13-15 ms of GPU a frame (DLSS-RR's upscale alone 2.7 ms),
so "hold 60" pulled the render down to 50%. Frame generation is now on by default (the person's rule: frame
generation first), and with it dynamic resolution aims at 16 ms a rendered frame (about 60 rendered, 120 on screen; full screen at
4K, DLSS Quality at Epic took ~26 ms, so the render resolution floats between DLSS Performance and Quality). Frame
generation is asked for again 3 s after the settings apply: asked while the window was still going full screen, it
never started. Saved settings get
it once (`FrameGenDefaulted`). `-DIQuality=0..4` (with `-DISettings`; light_ref.ps1 `-Quality`) tries a preset in a
test run without saving it.

Traced reflections stay at roughness 0.3 in every tier (`r.Lumen.Reflections.MaxRoughnessToTrace` in
DefaultEngine.ini, the person's choice for the shed's frame rate, 14 Dec).

Whether Cinematic holds 60 fps at 4K with DLSS is measured by the reference run (`light_ref.ps1`, which now applies
the player's settings); if it doesn't, frame generation goes on first (the person's answer in the plan).

## One exposure model (lighting plan L1, 17 Dec 2026)

Until L1 the exposure was a stack of cases added one playtest at a time: a day range, a night range out under the
sky, another under a roof, a third under a roof by day, a floor raised when a lamp was near, a dull-sky bias, a
compensation curve, and local exposure switched between day, night and roof values. Stepping in and out of the
shed switched rule sets (clunky), and the shed went black by day when the sun was made real. Now `ADISky::ApplyExposure`
is one model of the eye, with no "under a roof?" or "night?" in it:

- **Meter:** Unreal's histogram over the whole real range (`ev_range`, EV100 -5 to 17), its darkest tenth and
  brightest fifth left out, weighted to the middle of the view (`meter_centre`: a soft spot about a third of the
  view across, a runtime mask texture). What you look at sets the exposure.
- **How bright it looks:** `exposure_bias` and one curve by the scene's EV100 (`exposure_curve`): a moonless night
  is a night you can just see by (the person's choice), the shed under its lamps a little dim, overcast a touch
  brighter than metered grey, sun as metered.
- **Adjustment:** toward a brighter scene 3 stops a second, toward a darker one 1.2 (eyes adapt to light fast and
  to dark slowly), the last 1.5 stops of every change eased in (`r.EyeAdaptation.ExponentialTransitionDistance`):
  no step, no overshoot, a cloud's shadow passing is gentle. The old 0.8 / 0.6 took about 10 s to walk into the shed.
- **Local exposure:** the same everywhere and at every hour: highlight contrast 0.6 (a sunlit doorway from the
  shed, a lamp-lit foreground at night), shadow contrast 0.65 (corners), detail 1, blurred luminance blend 0.6.
- **Live trims** for the on-screen tuning (L7): `di.ExposureTrim`, `di.LocalHighlight`, `di.LocalShadow`,
  `di.MeterHigh`, `di.NightWhite`. Gone: `di.NightEvLo`, `di.NightHighlight`, `night_ev_open`, `night_ev_roof`,
  `night_lamp_ev_floor`, `night_local_*`, `lamp_near_*`, and the sky model's dull-sky exposure stops (still used
  for the fog's light).

Pass marks (the light references' walks and shed moments, `Tools/lights/light_ref.ps1 -Against before-L1`): from
the yard at noon the shed's back wall and a truck inside are readable; inside, corners show detail and the doorway
is not burnt white; walking in and out, brightness changes smoothly, settles in about a second toward bright and
a few seconds toward dark, never overshoots.

## Reference moments (lighting plan L0, 17 Dec 2026)

The lighting, sky and weather plan (Claude Doc "Dead Iron UE: lighting, sky and weather plan", thread "Build AAA
lighting and picture") tunes the picture against the truth rather than by description. Data/Lights/moments.json
lists the key moments (dawn mist in the glen, clear noon in the yard, the shed by day from outside and from
inside, walking in and out of the shed, drizzle on the moor, a shower over the hill, storm at dusk, golden hour on
a wet track, under the spruce at noon, a moonlit and a moonless night, the shed at night, the cab by day and by
night). `ADILightRef` (Source/DeadIron/Lights/DILightRef.h) stands a camera at each (in the world, the shed's frame or
a truck's), holds the clock, sets the weather, stands a Ranger if the moment wants one (lamps, cab light, the
shed's work lights), and records the frame rate, the game's picture and the same view path traced by Unreal's
path tracer (`r.PathTracing=True` in DefaultEngine.ini: its shaders only, not used in play). The walks record a
picture every 0.2 s for the eye-adjustment curve.

    powershell -ExecutionPolicy Bypass -File Tools\lights\light_ref.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" -Tag before-L1

`Tools/lights/light_ref_report.py` then writes Saved/LightRef/runs/<tag>/report/: per moment a sheet (game | path
traced | blue where the game is darker, red where brighter), the walk curves, and report.json (stops off the
truth overall and in the darks, grit in the darker half against the path tracer's, crushed and clipped shares,
fps and 1% low; walks: largest step, overshoot, settle time). `-Against <tag>` compares with an earlier run.
The path tracer does not draw everything the game does (Niagara rain, some water), so a reference is the guide
for light and shadow, not a pixel target. Welding and the torch up close need the tool in hand: judged in L7.

## On-screen check (Si-Beast)

Visual work is finished only when seen on screen. After building (`light_profiles`, `shed`,
`vehicle_materials` and the C++), look at and capture: noon yard, overcast, dusk, moonlit night, moonless
night, the shed by day and by night with its lamps, a truck's headlamps on the track at night (cut-off level,
kick-up left, beam in fog), the tripod light in the shed, the cab lamp, a wet track by day (trees mirrored).
Then the light checks (`help_shots.ps1` light shots) and the frame rate (60 fps with headlamps, work lights and
the shed's lamps lit; headlamps on the track: `-DIWaterTest -DIWaterTestClock=23 -DIWaterTestWeather=fog -DIWaterTestBeamView`, a camera over and behind the cab looking down the track). Tune `sky_looks.json` `physical` first; lamp brightness lives in `photometry.json`.

First screen pass (8 Dec, Si-Beast, 4K output): day exposure right; from the shed at night the moonlit yard was
black (a camera's single exposure), so night local exposure (`night_local_shadow_contrast`, 0.35: at 0.2 any faint light on the woods was lifted to lit green, at 0.5 the view from the shed went black) now lifts the
dark parts as the eye does; in fog weather the shed's lamps turned the fog a beige white-out, so each fitting has
a `fogScatter` (shed pendants and battens 0.3, work lights 0.35, torch 0.3, headlamps 0.07: at 1 a dipped beam in fog filled the view with a beige glow).

## DLSS (upscaling and ray reconstruction)

- NVIDIA's DLSS 4.5 plugin for UE 5.8 (v8.9.0, NGX 310.9.16, Streamline 2.14.16) goes in each copy's `Plugins/`
  with `Tools/release/install_dlss.ps1` (from the download in `G:\Dev\DLSS`; not in git, NVIDIA's licence).
  The Streamline umbrella plugin is left out (it needs DeepDVC). `package.ps1` runs it and fails if the packaged game has no `nvngx_dlss*.dll` / `sl.interposer.dll`
  (`-NoDlss` packages TSR only).
- Defaults (settings format 4): upscaler DLSS at Quality (67%), ray reconstruction on (`r.NGX.DLSS.DenoiserMode 1` with the plugin's denoiser cvars: Unreal's shadow and Lumen reflection denoising off,
  only with DLSS on and Lumen in use), frame generation and Reflex off (player options). With no plugin or no RTX
  card the game uses TSR (`FDISettings::HasDlss`).
- 60 fps must hold without frame generation. On-screen check: DLSS-RR against TSR on wet track reflections, the
  shed at night and foliage in motion; perf runs including the ford.

## Night glow on foliage (8 Dec)

On Si-Beast the far woods, fields and burns glowed green at night with no light on them: Lumen's surface cache
showed no direct light and no emissive there, but its indirect light was clipped white on the leaves and the
ground beside them. The leaves reflected about 0.5 (linear) and let through about 0.45 more, so Lumen's bounces
between leaves gained about tenfold; by day the sun hides it (3 to 8%), by night the open camera shows it.
`Tools/map/ue_foliage.py` now caps a leaf at `LEAF_MOST` 0.3 reflected and `LEAF_THROUGH` of that passed on.
The night sky light is also down to `physical.night_sky_light` (0.02: real starlight is far below the dome's captured glow; `di.SkyNight` tries values live), and the
aurora and noctilucent cloud scale with the night camera like the star dome's other glows.

The glow that stayed after that was stale bounce: the level loads in its own daylight before the clock is
applied, and Lumen refreshes far cards' radiosity only now and then (UpdateFactor 64), so far woods kept the
day's bounce. `ADISky::TickLumenFresh` clears Lumen's surface cache once (`r.LumenScene.SurfaceCache.Reset`)
a few frames after the first applied light and whenever the day's light jumps (clock moved, save loaded).

## Shadow cache

The sun's virtual shadow map keeps pages from frame to frame; anything Unreal thinks may move has its pages drawn
again every frame. The shed profile (14 Dec 2026, workfx check views at 2560x1440 on Si-Beast) found 6.4 ms a frame
of shadow drawing that way, from two things that never really moved:

- The estate's ground tiles: `M_EstateGround` has a World Position Offset (the rut patch's hole,
  `MF_GroundPatchHole`, and the burns' spate, `FloodRise`), zero nearly always. `Map/DIShadowCache` turns the
  tiles' offset evaluation off while `MPC_Ground.PatchBox.w < 0` and `MPC_Weather.FloodRise` is 0, and on again
  within a quarter of a second when either is wanted. The ground looks the same; only its shadow stays cached.
- The trucks' parts (tyre squash in the rubber; the condition look's dented copies): `Rigid` in the shadow cache,
  so their shadow is drawn again when they move or are remade. Parked wheels no longer creep round
  (`ADITruck` Draw ignores spin under 1e-3 rad/s).

Result (copy C, quiet GPU): shadows 6.4 -> 2.3-2.7 ms; the empty shed views ~53 -> ~64 fps. `di.ShadowCache 0` is
the old way, for comparing. Hidden canvas tilts also stop simulating (`di.ClothSleep`, Cloth/DICloth), which took
the game thread's 8 ms wait for cloth away.

Still redrawn every frame: the player's own body (skinned). Note `r.Shadow.Virtual.UseReceiverMaskDirectional`
(on by default) marks the dynamic half of every sun page uncached each frame, so the VSM "dynamic invalidated"
page count can't show this kind of saving; judge by the ShadowDepths pass time.

### Reflections on worn paint

The rest of the shed's cost on some launches was the workfx check's Ranger: dealt a sound, shiny look (its condition
is seeded from its name; `-DIConditionSeed=99` is the soundest, 858 rusty), its paint filled the view with surfaces
between roughness 0.3 and 0.4, each traced with hit lighting: Lumen reflections 5.1 ms against 1.8 for a rusty one.
`r.Lumen.Reflections.MaxRoughnessToTrace=0.3` (DefaultEngine.ini, the person's choice, 14 Dec 2026) brings the shiny
Ranger to 1.6 ms and all six views to 61-69 fps. 0.25 and 0.2 save nothing more. Not yet looked at: wet weather and
night (wet surfaces are smoother than 0.3, so they still trace).

## Dark patches (the catcher)

The person (17 Dec 2026, 0.19.0): "why do i sometimes get these dark patches as i drive along?" Their 4K picture
had most of the near ground pure black (RGB 0, puddle glints still bright) under a lit far hillside, by day (10:20,
dry). About 130 pictures on Si-Beast (their save's spot, the road from the yard, two drives) never showed it, so
the game catches it in play: `Weather/DIDarkWatch` (a world subsystem, local machines only).

- Every 1.5 s by day out under the sky (ADISky `DayLightShown` >= 0.7, `OpenShown` >= 0.6), the frame about to be
  shown is copied back from the card (Slate's `OnBackBufferReadyToPresent` + `FRHIGPUTextureReadback`: no stall)
  and the share of pure black pixels between 22% and 80% of the height is measured. Twice running over
  `di.DarkWatchShare` (0.25), with the top of the picture lit, counts as caught.
- Then, one at a time for 1.2 s each: water bodies and zones hidden, `r.VolumetricFog 0`, `ShowFlag.Fog 0`,
  `r.Lumen.DiffuseIndirect.Allow 0`, `r.Shadow.Virtual.Enable 0`, `r.AntiAliasingMethod 0`, then all back on.
  Each is set at the variable's own priority and put back, so the graphics settings still rule them.
- Log: `DI DARK caught` (camera, sky, ground and drawn water every few metres down the view), then
  `DI DARK <step> off: black A -> B  <-- clears it`. Pictures (960x540): `Saved/DarkPatches/<when>/`.
- At most once every 3 minutes, 4 times a game. `di.DarkWatch 0` turns it off. Remove it once the cause is fixed.


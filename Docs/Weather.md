# Day, night and weather

The estate's clock, sun and moon, its weather (rain, fog, wet ground, the burns in spate) and the sky that
shows it. Dead Iron's weather rules (`src/sim/weather.ts` at 64766a9) decide what the weather *is*;
torque-shed-ue's sky models (456b80e) decide what it *looks like*.

## Where things are

| Path | What it is |
|---|---|
| `Source/DeadIron/Sim/Weather/EstateWeather.*` | Dead Iron's weather in plain C++: spells dealt ahead from a seed (Mulberry32, bit-exact), the ground's two wetnesses (open, under forest), the burns' flood, the forecast card; the estate's calendar and clock, the sun, and each spell's full sky weather for the torque models; the broadleaves' season |
| `Source/DeadIron/Sim/Weather/Torque/` | torque-shed-ue's `SkyModel`, `WeatherModel`, `NightSky`, `StormSky`, `FitJson`, copied verbatim |
| `SimTest/Weather/` | `estate_weather_test` (golden traces from the original `weather.ts`), torque's `sky_test` and `weather_test` |
| `Source/DeadIron/Weather/DIWeather.*` | `ADIWeather`: the replicated weather and clock, the sun, the ground, `MPC_Weather` |
| `Source/DeadIron/Weather/DISky.*` | `ADISky`: the sky (sun light, sky light, atmosphere, fog, clouds, stars, moon, rainbow, valley mist, rain shafts, lightning and thunder) |
| `Source/DeadIron/Weather/DIWeatherFx.*` | `ADIWeatherFx`: the rain and snow round the camera (on the graphics card), the cover picture, splashes, drips off roofs and spray |
| `Source/DeadIron/Sim/Weather/Snow.*`, `Source/DeadIron/Sim/Vehicle/SnowGround.h` | Cold and snow: the air, snow lying and thawing, the sky in snow, grip and drag, drifts ("Snow" below) |
| `Source/DeadIron/Sim/Weather/Precip.*` | Plain C++ for it: the cover picture (`FCoverGrid`), the looks from drizzle to a blizzard (`PrecipLook`), gusts |
| `Tools/weather/rain_field.hlsl` | `M_DIRainField`'s vertex and pixel code (built into the material by `ue_build_weather.py`) |
| `Source/DeadIron/Weather/DICloudGuard.*` | Puts `M_DICloud` on the level's volumetric cloud before the first frame (or the engine's cloud if ours won't do) |
| `Tools/ue_build_weather.py` | Editor Python: makes everything in `/Game/Weather` |
| `Tools/weather/` | The golden-trace maker for the tests; `SOURCES.md` |
| `Data/Sky/` | The sky's tuning (`sky_looks.json`, read at run time: retune without a rebuild), cloud and star textures |

## How it runs

- The host owns the weather. `ADIWeather` sends its whole state (spells, wetness, flood, clock, clock
  speed, the clouds' drift) to everyone twice a second; every machine steps its own copy between, so all
  players see the same weather, sun, clouds and lightning (lightning comes from the server's clock).
- Every machine (not a dedicated server) spawns its own `ADISky` and `ADIWeatherFx`. Nothing of them is sent.
- A level needs only a directional light (tag it `DISun`), and should have a sky light, sky atmosphere,
  exponential height fog, volumetric cloud and an unbound post-process volume. `ADISky` adopts them,
  makes any that are missing, and sets them to the look the sky model was tuned with (sun 4,700 lux, sky
  light 1, fog 0.0018 with volumetric fog scattering mostly round (0.2 forward, albedo 0.85), histogram
  exposure 8.5 to 13.5 EV with bias 0.9 (the weather's opening on top, at most +1.2 in all), Lumen GI and
  reflections, the atmosphere's planet top 15 m under Ordnance Datum, clouds casting shadows). Whatever
  the level's builder set is overwritten at run time, so nobody else needs to tune those.
- A level without an `ADIWeather` gets one spawned on the host (`UDIWeatherSpawner`) if it has a sun.
- All light is dynamic: Lumen for the bounce and the sky, virtual shadow maps for the sun's and the moon's
  shadows (the same directional light turns to the moon once the sun's light has gone and the moon is up).
- Under showers and heavy rain `ADISky` lays a made-up ring of showers round the estate (from the spell's
  start, the same on every machine) so showers can be seen coming, with their rain shafts and, in a
  thunderstorm (about a third of heavy spells), their lightning and thunder.
- Every game minute the estate's ground takes the weather's wetness:
  `ADIEstate::Find(World)->MutableGround()->SetWetness({Open, Forest})` on every machine.

## Rain and snow

Rebuilt for the rain and snow plan (7 Dec 2026). `ADIWeatherFx`, one per machine, never sent:

- **Falling drops on the graphics card.** Two fixed meshes of quads (a `UProceduralMeshComponent` each, one quad
  a drop, made at start): a near layer (16,000 by default, a 26 m box round the camera, 4 m below to 10 m above)
  and a far layer of soft, wide, faint sheets (three eighths as many, out to 60 m, from 9 m away). The material
  `M_DIRainField` (`Tools/weather/rain_field.hlsl`) places every drop in the vertex shader: its fixed place in a
  box that wraps round the camera, carried by the wind's and the fall's travel so far (`Drift`, summed in C++
  and wrapped at whole boxes; fall speeds are in sixteenths so nothing jumps), facing the camera and stretched
  along the way it moves against it. Snow is the same quads drawn round, slow and wandering. Lit through the
  translucency volume (`Volumetric PerVertex NonDirectional`): headlamps, floodlights, work lights and the
  lightning's flash light it. `PrecipLook` (Sim/Weather/Precip) sets how many, how fast, long and faint from
  the sky's rain (mm/h), snow (cm/h) and air; gusts (`GustAt`, from the server's clock) drive curtains of rain
  25 m apart across the wind.
- **The cover picture** (`FCoverGrid`): 128 x 128 cells of 50 cm (64 m) round the camera, fixed to the world,
  each the height rain stops at there, from line traces straight down (384 a frame, asynchronous; first the
  cells not yet known, nearest first, then the 12 m round the camera again and again for moving trucks, then
  the rest). Sent to the material as a float texture (`CoverTex`, cell = `floor(xy / 50) mod 128`): a drop
  below the height is not drawn. The pawn is ignored; everything else that blocks Visibility is cover.
  `OpenToSky` (the exposure's, the sound's) is still one trace up from the eye.
- **Splashes** land on what the picture says (ground, roofs, bonnets); **drips** fall off every edge the
  picture shows dropping 60 cm or more (roof edges, gutters, sills), splashing where they land, for about
  four minutes after the rain; **spray** puffs lift off in heavy rain, and `Mist()` thickens the fog's second
  layer near the ground (`ADISky::SetGroundMist`).
- Rain rings on puddles and burns, and beads on the trucks, were already there (Docs/Wet.md, Docs/Water.md).
- `-DIRainDrops=<n>`: the near layer's drops (default 16,000, up to 40,000); `ADIWeatherFx::SetQuality` scales both.

## Snow

A layer over Dead Iron's weather (its spells are dealt exactly as before; the goldens stay exact).
`Sim/Weather/Snow` (plain C++, `SimTest/Weather/snow_test`):

- **The air**: Kintyre's coast by the calendar (about 4.5 C in late January, 14.5 C in late July), the
  hour (warmest at 15:00, a clear day's swing 4 C either side, a dull one 1.2), each spell's chill (a hash
  of when it starts: a cold snap of 3 to 9 C, about two winter spells in five and one summer spell in
  eight), a held chill (`W.Chill`: the snow presets, `-DICold=`) and 6.5 C a kilometre up the hill.
- **What falls**: snow at or under 0.5 C, sleet to 2.5, rain over (`SnowShare`), 0.7 cm of snow a mm. So
  it snows by the calendar in winter and on the high ground whenever it is cold enough; `ColdSky` gives the
  sky the air, rain and snow, lying depth (the sky model's snow light), the words and the visibility in snow.
- **Lying snow** at 0, 120, 240, 360 and 480 m (`FWeatherState::Snow`), stepped with the weather on every
  machine and sent by the host (`FDIWeatherRep::Snow`), saved with the game: builds with the fall, settles,
  melts with warm air, rain and daylight; thawing it is slush, slush freezing is ice. Meltwater soaks the
  ground and fills the burns (W.Open, W.Flood).
- **Driving** (`Sim/Vehicle/SnowGround.h`, read by the truck sim through `ITerrain::SnowAt`; the estate's
  ground has it from `ADIWeather` every game minute): less grip (fresh, more when packed by wheels, worst on
  ice under thin snow, a little more in slush), a mud tread or tracks losing less; deep snow drags like soft
  ground so trucks sink, rut and can bog in drifts. Times the difficulty: 0.6 settled, 1 changeable, 1.35 wet
  (Settings > Gameplay > Weather, the person's choice 7 Dec 2026). Drifts: `DriftAt`, 0.35 to 2 times the
  open depth, an integer hash the snow's look shares bit for bit.
- **The look**: falling flakes are `M_DIRainField`'s quads drawn round, slow, wandering on the wind
  (`PrecipLook`), sleet between. Lying snow is `M_DISnowCover` (`Tools/weather/snow_cover.hlsl`), a
  post-process on `ADIWeatherFx` (on only while snow lies) over the lit scene: whitening what faces the sky,
  steeper faces as it deepens, patchy while thin, drifted, none under cover (the cover picture) and thinning
  near eaves, none on water or unlit things, lit by the light the surface under it got. Wheels' tracks
  (the ground's rut picture: wheels sink in snow) show packed and grey, filling as fresh snow falls
  (`SnowFresh`). Slush greys it. MPC_Weather: `Snow` (cover at the camera, as before), `SnowB0..4`,
  `Slush`, `Ice`, `SnowFresh`, `SnowFall`, `Air`.
- **Settings**: Gameplay > Season (a start date: autumn, Dead Iron's own; winter; deep winter; spring;
  summer); Gameplay > Weather has "Always snowing" and "Always blizzard" (cold held, -14 and -16 C).
- **Command line** (host): `-DICold=<C>` colder by that much, `-DISnow=<cm>` snow lying from the start.

### Cold trucks, screen and quality (R5)

- `FTruckSim::Air` (C) is set by `UDITruckCab` from `AirAt` at the truck's height. Below 5 C a cold engine turns over slower (starter torque down to -33% at -10 C) and needs more revs to fire (up to +25%), both fading as `Warm` rises. Above 5 C nothing changes, so the drive goldens hold.
- `CabKit::StepScreenMist` / `StepScreenSnow`: mist builds in cold damp air with no heater, snow settles on a parked screen; the heater (engine warmth) and wipers clear them. Glass reads `ScreenSnow` and `ScreenMist` (screen_rain.hlsl mode 1).
- Settings > Graphics > "Rain and snow" (`RainSnow`, -1 follows the overall level) sets `ADIWeatherFx::SetQuality` to 25/50/75/100% of the drops and flakes.
- Hands-off check: `-DIRainTest` runs storm, cover, fps, snow, fps, thaw and logs `DI TEST PASS rain` (or FAIL with the step) then quits. It needs 60 fps average in storm and snow.

## Frames and clock

- UE Z 0 is Ordnance Datum, Z = metres x 100. X is east, Y is south. The field's middle is UE (0, 0), at
  55.53 N, 5.55 W (BNG 174000, 632000). `ADISky::GeoAt` turns a level place into latitude, longitude and height.
- The game starts on 7 September 2026 at 10:00 BST. A day lasts 30 real minutes (Dead Iron's). The clock
  is local time (BST from the last Sunday in March to the last Sunday in October).

## MPC_Weather (`/Game/Weather/MPC_Weather`)

Set every frame by `ADIWeather`. Builders that make the collection first keep these names and ids
(`make_mpc` in `ue_build_weather.py` and the foliage builder both keep the other's parameters).

| Name | Meaning |
|---|---|
| `WetOpen`, `WetForest` | Dead Iron's ground wetness in the open and under trees, 0..1 |
| `Wetness` | How wet the open ground looks, 0..1 (`(WetOpen - 0.08) / 0.77`) |
| `Puddles` | Puddles standing, 0..1 (`(WetOpen - 0.5) / 0.4`) |
| `Rain` | Rain falling now, 0..1 |
| `Flood`, `FloodRise` | The burns' spate 0..1, and how many metres they stand above their usual level |
| `Wind`, `WindX`, `WindY` | Sway strength, and the way the wind blows (unit vector, X east, Y south) |
| `Night`, `DayLight` | 1 - day light, and the day light 0 night .. 1 day |
| `Fog` | Dead Iron's fog, 0..1 |
| `CloudShadow` | The old noise cloud shadows' amount (0 where the drawn clouds cast their own) |
| `LeafGlow` | Light through the leaves (dimmer under a dull sky) |
| `LeafFresh`, `LeafTurn`, `LeafDrop` | The broadleaves' season: spring green, autumn colour, bare |
| `Snow` | Lying snow's cover where the camera is, 0..1 (`SnowCover`) |
| `SnowB0`..`SnowB4`, `Slush`, `Ice`, `SnowFresh`, `SnowFall`, `Air` | The lying snow's depth (m) at 0..480 m, thaw, ice, fresh fall, falling now, the air (C) ("Snow" above) |
| `Time` | Server seconds, wrapped at an hour (for materials that move) |

`MPC_Sky` is torque-shed-ue's, for the sky's own materials only.

## Controls

- Command line (host): `-DIWeather=dry|showers|steady|heavy|fog|storm` (that spell now, for six game
  hours), `-DIClock=<hour>`, `-DITimeScale=<x>` (1 = Dead Iron's 30 minute day),
  `-DIDifficulty=settled|changeable|wet`, `-DIWeatherSeed=<n>`.
  Any machine: `-DIExposure=<stops>` (trim), `-DIRainDrops=<n>` (near drops, default 16000), `-DIEngineCloud`.
- Console (host): `di.Weather <kind> [hours]`, `di.Clock <hour>`, `di.TimeScale <x>`, `di.Forecast`.

## Building the assets

Once on the PC, before the level builders: `UnrealEditor-Cmd <repo>\DeadIron.uproject -ExecutePythonScript="<repo>\Tools\ue_build_weather.py"` (the script path must be absolute: a relative one is looked for in the engine's Binaries folder). It logs
`[DeadIron] weather assets PASS` when everything in `/Game/Weather` is made. Run it again after a change
to the script or to `Data/Sky` textures; `sky_looks.json` needs no rebuild.

## Light check

0.2.0 came out white in the estate looking sunward: the estate builder saved its volumetric fog with
0.7 forward scattering (a veil about twenty times brighter toward the sun), and the camera's exposure
stopped at 11.5 EV, too low to stop down for it. `ADISky` now sets the fog's scattering itself and lets
the exposure go to 13.5 EV, and caps the bias at +1.2. The other way, 0.2.0's shed was near black by day: under a roof
(`OpenToSky` low) the camera may now open 2 stops below the level's lowest, and the shed's lamps are
6,000 lm each (were 2,600). The light test checks this on the PC every run:
`Tools/help/help_shots.ps1` takes the shots in `Data/Help/shots.json` that carry `"light"` (a sunward view
from the estate yard at 13:00 in dry weather, an overcast one, the yard from the player's eyes, and
inside the yard's shed looking at its back wall, which must not be too dark: mean at least 0.12) and fails
if a picture's mean brightness is over 0.68 or more than a tenth of it is burnt out (`LIGHT PASS`/`LIGHT
FAILED` lines). The tool shots (`"tint"`) check a tool in hand shows its paint (Docs/Tools.md).

After all the builders, `Tools/weather/ue_check_mpc_users.py` (same way, absolute path) lists any
material or function whose collection parameter nodes don't resolve, and logs `[DeadIron] mpc check PASS`.
`ue_build_weather.py` leaves `MPC_Weather` and `MPC_Sky` untouched when they already have every parameter
with its default; writing them back changed the ids other builders' materials were made against.

## Tests

`SimTest/Weather`: `estate_weather_test` compares the C++ weather with traces of the original
`weather.ts` for three seeds (kinds, random numbers and spells exactly, numbers to 1e-9, the forecast
card's words), and checks the clock, sun, leaf season and sky per weather. To make the traces again:
`Tools/weather/make_weather_gold.sh` (Node 22).

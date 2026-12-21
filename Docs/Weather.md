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
| `Source/DeadIron/Weather/DIWeatherFx.*` | `ADIWeatherFx`: the rain, snow, splashes and ground mist round the camera (Niagara GPU systems), the cover picture, drips off roofs and spray |
| `Source/DeadIron/Weather/DIWeatherNiagaraBuilder.*` | Editor only: builds `NS_DIRain`, `NS_DIRainSplash`, `NS_DISnow`, `NS_DIMist` (called by `ue_build_weather.py`) |
| `Tools/weather/niagara_weather.hlsl` | Those systems' particle spawn and update code, one section an emitter stack |
| `Source/DeadIron/Sim/Weather/Snow.*`, `Source/DeadIron/Sim/Vehicle/SnowGround.h` | Cold and snow: the air, snow lying and thawing, the sky in snow, grip and drag, drifts ("Snow" below); frost in the ground, which firms soft ground (game loop L5, Docs/Loop.md "Weather windows") |
| `Source/DeadIron/Sim/Weather/Precip.*` | Plain C++ for it: the cover picture (`FCoverGrid`), the looks from drizzle to a blizzard (`PrecipLook`), gusts |
| `Tools/weather/rain_field.hlsl` | `M_DIRainField`'s vertex and pixel code: the fallback rain if the Niagara systems aren't built |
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
- The clouds and the rain come from one place, the weather field (below), so it never rains from a blue
  sky. The old made-up ring of showers (`TickRing`) stands only if the field isn't up.
- Every game minute the estate's ground takes the weather's wetness:
  `ADIEstate::Find(World)->MutableGround()->SetWetness({Open, Forest})` on every machine.

## The weather field (L4, 17 Dec 2026)

`Sim/Weather/WeatherField.h`, `SimTest/Weather/weather_field_test.cpp`. Before it the rain was switched on
estate-wide in bursts while the sky drew its clouds on its own, so a shower burst often fell from a blue sky.

- **The regime**: the weather over the whole area for a game hour (cloud at three heights, rain as an area
  mean, wind, air, how showery). It comes from the spells (`SpellRegime`), from the place's records or from
  the live feed (below). Places upwind see it first: a front crosses at `FrontKmPerHour` (6 km a game hour),
  with high cloud about 3 game hours ahead and mid cloud 1.5 ahead.
- **Shower cells**: in showery weather cells are dealt from a hash of the time slot (the same on every
  machine, nothing sent), live 110-300 real seconds and drift with the real wind. Rain falls only from a
  cell's core, and wherever it rains the low cloud is forced to `ClosedCover` (0.95, a closed sheet in
  `M_DICloud`). Steady rain falls from patches of a moving noise inside the regime's sheet.
- **One answer for everything**: `ADIWeather::WeatherAt(location)` is the weather at a place. The sky
  (`ApplySky`, at the camera), the rain shafts (`ADISky::TickRainShafts` from `ShowersNow()`), the cloud
  picture (`FieldNear`/`FieldWide` painted round the camera, `map_repaint_s` 4 s) and the things that get wet
  where they are (cab, wipers, leaks, ripples, mist, sounds: `Rain01At`/`Rain01Here`) all read it. The
  estate-wide sims (wetness, burns, mud drying) keep the area mean.
- **Closed means closed** (18 Dec, after the first Si-Beast run): steady rain's deck is whole between its
  bands (`weather_field_test`); the cloud material's edge detail can't eat through a closed sheet; once the
  cloud at the camera closes (sun block 0.9 to 0.96, `deck_dims_sun` 1) the sun dims and widens and the drawn
  cloud shadows fade, so no full 120,000 lux sun under rain.
- **Showers are towers wherever they are**: the weather map's alpha is the CAPE; where the map's low cloud
  is closed and unstable `M_DICloud` heaps the low layer up to that shower's own top (MPC_Sky `CellBase`,
  `CellPerA`, `CellMax`), and `ADISky` raises the drawn layer to the tallest shower within 60 km.
- **The map is painted fast** (18 Dec hitch fix): `ADISky` paints the cloud's weather map with
  `Sim/Weather/WeatherMapFast` (`DIWeatherMap::Paint`), the same bytes as torque-shed-ue's `PaintWeatherMap`
  but with each grid's wind and forecast step worked out once per paint, not per texel (the copy walked the
  whole 129 x 129 grid at every texel: a 1.9 s game-thread frame every 4 s repaint). `weather_map_fast_test`
  holds it to the copy's map within a byte and under 30 ms.
  The lightning's storm cells (`DIWeatherMap::StormCells`, every 5 s) use the same fast grids
  (`FFastGrids`): the copy's `StormCells` took ~60 ms there; the test holds the cells identical and under 5 ms.
  `-DINoLightning` holds flashes, bolts and thunder off (reference pictures of a storm repeat run to run).
- **The cloud's diffuse fill** (19 Dec, Si-Beast round 13): the engine's cloud left out most of the light
  bounced round inside a deck (a steady-rain base drew 153 cd/m2 against the budget's 2,555), and its
  ground-bounce switch (`cloud_ground_light`) filled only a little of it, with speckle and a grainy edge, so it
  is off. M_DICloud now emits Extinction x `CloudFillR/G/B` (MPC_Sky, set by ADISky each frame from the budget's
  `BaseLum` x `BaseColour` x `cloud.cloud_fill_share`), so deep in cloud the radiance tends to the budget's base.
- **The beam follows the cloud drawn toward the sun** (19 Dec): `DIWeatherMap::CoverTowardSun` reads the painted
  weather map (what M_DICloud draws) where the sun's ray crosses the low and middle layers; ADISky passes it to the
  budget (`SunRayLow/Mid`), which gives `SunThrough` (the share of the clear beam reaching the camera) and
  `BeamClosed`. The lighting side hangs the directional's strength, softness and cloud-shadow strength off those.
- **The cloud is drawn out to the horizon** (19 Dec, round 16): the engine stops tracing cloud at 50 km, so a deck
  1 km up ended a degree above the horizon and the bare (beam-cut, near black) sky showed in a strip under it.
  ADISky sets `TracingMaxDistance` from `cloud.cloud_tracing_max_km` (180; a 1 km deck meets the horizon ~115 km off).
- **Stars hide behind the cloud drawn where you look** (19 Dec): M_DIStars wears the weather map (ADISky's
  `StarMid`) and looks up the view to the low and middle bases (`StarLowM`/`StarMidM`, metres above the
  camera), putting the stars and moon out behind cloud there, not only under the cover overhead.
- **Rain shafts are lit by their own cloud** (19 Dec): `M_DIRainShaft`'s light is the `Light` parameter ADISky
  sets per shaft from the budget (`DILight::UnderShowerLux`: the sun and sky above mixed white through the
  shower's depth, 80, or 144 when thundery) times `shaft_light` 0.13; it was the clear-air sun's illuminance
  (a pink-white shaft under a black storm at dusk). The streak noise is sampled without a Frac (no seam/grain).
- **On-screen check**: `-DISkyRainTest` (Weather/DISkyRainTest) films the sky above the player through
  showers, a front arriving, steady rain and a storm, and fails if a raining frame is more than 12% blue
  sky (`-DISkyRainShots=<folder>` keeps the pictures).

## Real weather records (L5, 17 Dec 2026)

The Weather setting's first choice, and the default, is **Real weather for this place**:
`<map>/Weather/records.bin` (`Sim/Weather/WeatherRecords.h`, `SimTest/Weather/weather_records_test.cpp`)
holds every hour of 1975-1989 for the map's middle from ERA5 (Copernicus/ECMWF, via Open-Meteo's open data
on AWS, CC BY 4.0, credited in the map's credits): low, mid and high cloud, rain, snow, air, dew point,
wind at 10 m and 100 m, gusts, pressure. About 3.4 MB a map.

- A game date plays the same date of a record year: record year = 1975 + ((year + offset) mod 15), the
  offset dealt from the weather seed and kept in the save (`RecordYear`), so each game has its own run of
  years. A game hour is a record hour.
- The records give the regime (cloud, rain, wind aloft, fog when the air is saturated and calm) and
  Dead Iron's spells for the forecast card, the ground and the burns (`SpellsFromReal`, every 0.1 game h);
  the snow reads the real air (`FWeatherState::AirSea`).
- **Live weather** (needs the internet): the host fetches Open-Meteo's forecast for the place every half
  hour (yesterday, today and tomorrow, hourly) and plays it from the real time now; joined players get the
  hours with the weather. If it doesn't come, the records stand in. Open-Meteo's free service is for
  non-commercial use.
- Made-up weather (settled, changes by itself, wet) is still there, as before.
- Making records: `python -I Tools/mapbaker/fetch_records.py --lat <lat> --lon <lon> --out <map>/Weather/records.bin`
  (needs numpy, omfiles, fsspec and s3fs; about a minute). The map baker runs it for every baked map
  (step "Weather and writing the map"); a map without records plays on the made-up weather.

## Rain and snow

Rebuilt for the rain and snow plan (7 Dec 2026), and moved onto Niagara the next day. `ADIWeatherFx`, one
per machine, never sent:

- **Falling rain: `NS_DIRain`**, two GPU emitters. The near one (16,000 drops by default, a 26 m box round
  the camera, 4 m below to 10 m above) and a far one of soft, wide, faint sheets (three eighths as many, out
  to 60 m, from 9 m away). Each drop is spawned somewhere in its box (rain that starts fills the air at once),
  keeps its own random numbers (size, so its fall speed: 5 to 9 m/s by size; how it takes the gusts; how
  bright), falls carried by the wind and its gusts, and wraps round the box as the camera moves, so the drops
  stay put in the world while you drive through them (the boxes are centred a little ahead of a moving
  camera, `Lead`). Drawn as a velocity-aligned sprite along the way it moves against the camera, as long as
  it moves in `Look.Stretch` seconds (a sixtieth: 13 cm at 8 m/s). **A drop is as wide as a drop**: 1 to 2 mm
  mostly, a few near 4 (`Look.Width`). Narrower than a pixel and a half (`User.Px`, the pixels really drawn
  under the upscaler) it is drawn that wide and as much fainter, so a far drop is a faint hair. (Until 0.16.0
  its width grew with distance, 6 cm at 10 m in the far layer: "surely these arent realistic sized rain
  drops".) It fades in near the eye
  and out at the box's edge, thicker in the curtains the gusts drive across the yard 25 m apart. A drop that
  meets a roof, a cab or the ground (the cover picture) or anything in front of it on screen (the scene's
  depth: a truck that drove under it) starts again at the top. How many: count / lifetime spawned a second
  (`User.NearRate`, `User.FarRate`) from `PrecipLook`.
- **Lit per pixel.** `M_DIRainDrop` is translucent with Surface ForwardShading: every headlamp, floodlight,
  work light and lightning flash lights each drop where it is, with a specular highlight running down the
  drop's round face (its normal curves across the streak) and the scene bent behind it (pixel normal offset
  refraction, water's 1.33). Rings and flakes are lit the same way. Drops and flakes also glow with a share of
  the sky light (its cube map looking up: the light a drop or a flake scatters from the whole sky, which a thin
  lit sprite leaves out; without it a white flake is exactly the grey of an overcast sky and can't be seen).
  It follows the sky, so at night only the lamps show them.
- At night the rain shows only where a lamp shines on it (the person, 14 Dec 2026). `NIGHT_BOUNCE` (3 %) is what is
  left at night of the bounced light and the sky's glow on M_DIRainDrop and M_DIRainRing, and their refraction fades
  out with distance (drops 0.6 to 2.5 m, rings 3 to 8 m): the bend is the same share of the screen at any distance, so
  a far drop showed a piece of a lit wall or field against the dark sky. By day both are as they were.
  It goes with the drop's opacity too: refraction doesn't heed opacity, so a drop hidden (in a cab, say) still bent
  what was behind it, a bright or dark streak with none of the drop's own colour (`di.Rain.Tag` can't show those).
- From a seat in the nearest truck (`//@cab`, `sat`) nothing splashes, pings or drips on anything in her cab's plan up
  to her roof, with a margin at speed for the scene's depth being a frame old. Only the nearest truck's cab is known.
- **Splashes: `NS_DIRainSplash`.** Where drops land, more the harder it rains, most of them near, on the real
  surface: the cover picture says how high rain stops round there (in 50 cm cells, so a bonnet and her cab's
  roof share one), and the scene's depth (`QuerySceneDepthGPU`) finds the surface itself, its place and its
  normal. A splash goes only where that surface is in view, faces up and is open to the sky (as high as the
  cover picture's stop over it); in grass and leaves at the ground's height it lands on the ground among
  them. Six droplets a splash, 2 to 4 mm: five a crown thrown a few centimetres up off the surface along its
  normal and out round it, the sixth bouncing straight up the middle, each gone as it falls back (`Droplets`).
  **Pings** (`Pings`): the drops that strike the nearest truck within 25 m (`User.TruckAt`, `TruckX`,
  `TruckVel`), as many again on her alone, bouncing higher and wider off her metal and going along with her.
  They land on what the scene's depth shows, so not on her glass, which isn't in it, nor on what is seen through it
  inside her cab: `CabGlass` and `CabBack` (her windscreen's slope and behind her seats, `UDITruckCab::Inside`)
  rule that out, as they do the falling drops blown in under her roof (`RAIN_UPDATE`). A ring spreading flat
  (`Rings`, `M_DIRainRing`, its ripple's two faces catching the light) on water, and a thin one of a few
  centimetres, gone in a seventh of a second, on hard level ground. Water: the burns, fords and sea are drawn with no collision, so the cover traces find their bed and
  `ADIWeatherFx` lifts each such cell to the water's surface (`IWater`) and marks it water (the cover
  texture's G). The splashes are placed where drops land, not spawned by each drop's collision: a GPU emitter
  can't send events, and as many land as fall.
- **Snow: `NS_DISnow`**, near and far like the rain but packed closer: three times the drops' count in a 16 m
  box (3 m below to 7 m above the eye), two and a half times the far ones. Clumps of flakes 1 to 5 cm (bigger the harder it snows; big
  flakes fall faster, about a metre a second), drifting with the wind and carried round by the air's eddies
  (a curl noise: swirls that don't bunch them, harder in the gusts), tumbling as they go (spinning, and
  flattening as they turn edge on). A flake that meets a roof, a bonnet or the ground (the cover picture or
  the depth) settles there, stops and fades in two seconds. A flake is never drawn smaller than about two pixels (a
  far one is drawn that big but fainter). `M_DISnowFlake`: a soft round, slightly ragged clump, lit per pixel.
- **Ground mist: `NS_DIMist`**, banks of mist 5 to 11 m across drifting low over the ground within 30 m in
  heavy rain and blizzards (`Look.Mist`), carried by the wind, swirling and turning in the gusts, fading in
  and out over seven to twelve seconds and out near the camera. `M_DIMist` is lit through the translucency
  volume without direction (it glows in the lamps and takes the sun's shadow, toned by the sky light and the
  sun so it reads a soft grey in daylight, never white blobs), thin (`User.Mist` 0.1) and soft where it meets
  things (300 cm), its edges from the cloud noise, cubed so they feather out. It replaces the fog's second layer near the ground, which only stands in if `NS_DIMist` isn't
  there (`ADISky::SetGroundMist`).
- **The cover picture** (`FCoverGrid`): 128 x 128 cells of 50 cm (64 m) round the camera, fixed to the world,
  each the height rain stops at there (and whether that is water's surface), from line traces straight down (384 a frame, asynchronous; first the
  cells not yet known, nearest first, then the 12 m round the camera again and again for moving trucks, then
  the rest). Sent to the systems (`User.CoverTex`, a texture data interface: cell = `floor(xy / 50) mod 128`,
  with the camera's place in its 64 m square, `User.CoverEye`, so the GPU needs no world position it can't
  hold precisely) and to the lying snow. The pawn is ignored; everything else that blocks Visibility is
  cover. `OpenToSky` (the exposure's, the sound's) is still one trace up from the eye.
- **Drips** fall off every edge the picture shows dropping 60 cm or more (roof edges, gutters, sills),
  splashing where they land, for about four minutes after the rain.
  `NS_DIRunoff` draws them, never inside the nearest truck's cab; only if it isn't there are they short-lived
  droplets on an instanced mesh (`M_DIRainSprite`), as are the splashes if `NS_DIRainSplash` isn't there.
- **How they're built.** `Tools/ue_build_weather.py` makes the four materials and then calls
  `UDIWeatherNiagaraBuilder::BuildWeatherNiagara` (editor C++: Unreal's Python can't author Niagara graphs):
  each emitter is the engine's Minimal emitter set to GPU, fixed bounds round the camera, a Spawn Rate read
  from a user parameter, the attributes the code keeps (`DIState`, four random numbers; `DILand`, a flake's
  time since landing) and a Custom HLSL node last in the particle spawn and update stacks whose body is a
  section of `Tools/weather/niagara_weather.hlsl`, the cover picture and a collision query (the scene's
  depth) on its pins. It logs `[DeadIron] weather: NS_... made` for each, and `weather assets PASS` when all
  of `/Game/Weather` built.
- **The fallback.** If `NS_DIRain` or `NS_DISnow` won't load, the old quads moved on the graphics card stand
  in: two procedural meshes wearing `M_DIRainField` (`Tools/weather/rain_field.hlsl`), lit through the
  translucency volume.
- Rain rings on puddles and burns, and beads on the trucks, were already there (Docs/Wet.md, Docs/Water.md);
  the windscreen's rain and wipers are the cab's (unchanged).
- `-DIRainDrops=<n>`: the near layers' drops (default 16,000, up to 40,000); `ADIWeatherFx::SetQuality`
  (Settings > Graphics > Rain and snow) scales the rain, snow, splashes and mist.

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
  (Settings > Gameplay > Weather, the person's choice 7 Dec 2026). Drifts: round what stands in the wind
  where worked out, else `WindDrift` (0.2 to 2.6 times the open depth), and packed snow from the tracks
  ("Lying snow" below), the same numbers the materials draw.
- **The look**: falling flakes are `NS_DISnow` ("Rain and snow" above), sleet both systems at once. Lying
  snow on the ground, the yard, the shed and the trucks is their own materials' ("Lying snow" below); on
  everything else (trees, props) it is `M_DISnowCover` (`Tools/weather/snow_cover.hlsl`), a
  post-process on `ADIWeatherFx` (on only while snow lies) over the lit scene: whitening what faces the sky,
  steeper faces as it deepens, patchy while thin, drifted, none under cover (the cover picture) and thinning
  near eaves, none on water or unlit things, lit by the light the surface under it got. Wheels' tracks
  (the ground's rut picture: wheels sink in snow) show packed and grey, filling as fresh snow falls
  (`SnowFresh`). Slush greys it. MPC_Weather: `Snow` (cover at the camera, as before), `SnowB0..4`,
  `Slush`, `Ice`, `SnowFresh`, `SnowFall`, `Air`.
- **Settings**: the season is the month on Gameplay > Start date (the Season row was removed 18 Dec at
  beenster's request); Gameplay > Weather has "Always snowing" and "Always blizzard" (cold held, -14 and -16 C).
- **Command line** (host): `-DICold=<C>` colder by that much, `-DISnow=<cm>` snow lying from the start.

### Cold trucks, screen and quality (R5)

- `FTruckSim::Air` (C) is set by `UDITruckCab` from `AirAt` at the truck's height. Below 5 C a cold engine turns over slower (starter torque down to -33% at -10 C) and needs more revs to fire (up to +25%), both fading as `Warm` rises. Above 5 C nothing changes, so the drive goldens hold.
- `CabKit::StepScreenMist` / `StepScreenSnow`: mist builds in cold damp air with no heater, snow settles on a parked screen; the heater (engine warmth) and wipers clear them. Glass reads `ScreenSnow` and `ScreenMist` (screen_rain.hlsl mode 1).
- Settings > Graphics > "Rain and snow" (`RainSnow`, -1 follows the overall level) sets `ADIWeatherFx::SetQuality` to 25/50/75/100% of the drops and flakes.
- Hands-off check: `-DIRainTest` runs storm, cover, fps, snow, fps, thaw and logs `DI TEST PASS rain` (or FAIL with the step) then quits. It needs 60 fps average in storm and snow.
- Pictures: `-DIRainShots=<folder>` writes `rain_night.png` (a held storm at 01:00 beside the nearest truck under the open sky, her headlamps on, looking along her beams) and `snow_hill.png` (a blizzard on the highest ground within 300 m at 13:00, looking level across the valley), then quits. `-DIRainShotHour=<h>` moves the first picture's hour, `-DIRainShotSnow` makes it snow in it too, `-DIRainShotDiag` takes the night picture apart after it (`diag_*.png`: lamps off, no volumetric fog, no fog, no sky light, no clouds, the old 6,500 K white balance, meter top 98%, night EV floor 1.5, night local highlight contrast 0.5 alone and with EV floor 0.5, the sky (steeply up) with lamps on/off, the beams from above and along them dry; live tuning cvars `di.NightEvLo`, `di.MeterHigh`, `di.NightWhite`, `di.NightHighlight`), `-DIRainShotUI` keeps what's drawn over the view (Niagara's debug HUD: `-ExecCmds="fx.Niagara.Debug.Hud Enabled=1 ..."`).

### Lying snow

Real snow in the surfaces' own materials, with depth, tracks, drifts and runoff (Niagara rain and snow
round 2). Pictures: `-DIRainShots=<folder> -DIRainShotSet=surfaces` writes `snow_tracks.png`,
`snow_tracks_top.png` and `rain_runoff.png` round the nearest upright truck out from under the trees.

- **In the materials**: `Tools/weather/snow_surfaces.py` (run last by `Tools/ue_build_weather.py`, and by
  the estate, ground and yard builders when they remake a material) puts two Custom nodes from
  `Tools/weather/snow_surface.hlsl` between each material's own outputs and its pins: STATE (how far snow
  covers it, its depth, how packed, a boot print in mud) and LOOK (the colour, roughness and a world normal).
  World-aligned: the depth at the point's height from `SnowB0..4`, what faces the sky (deeper snow takes
  steeper faces), patchy while thin. Surfaces: `M_EstateGround`, `M_BakedGround` (Nanite tessellation,
  displaced by the depth, 120 cm full scale, through `UDIWeatherNiagaraBuilder::SetSnowDisplacement`
  because Python can't reach the Displacement pin), `M_GroundPatch` (the rut patch: World Position
  Offset), `M_GreyBox`, `M_ShedSurface`, `M_DIVehiclePaint` (and `M_DIVehicleSurface` where it exists).
  Re-running the builder brings the nodes' code up to date. They write Specular 0.47, which tells
  `M_DISnowCover` to leave them alone. `Config/DefaultEngine.ini`: `r.Nanite.AllowTessellation=1`,
  `r.Nanite.Tessellation=1`.
- **Kept out by cover**: `RT_DISnowCover` (128 x 128 RG32F, the cover picture's 50 cm cells: R the
  height rain and snow stop at, G the drift), its four nearest cells blended so a roof's edge ramps rather
  than steps. None under a roof, a truck or in the shed.
- **Tracks**: `Sim/Weather/SnowField.h` (`SnowField()`): 1024 x 1024 cells of 6.25 cm over 64 m,
  wrapping and fixed to the world, moving with the camera in 4 m blocks (cells coming into the window are
  cleared). Two bytes a cell: snow pressed, a boot print in mud. Wheels press it from the truck sim
  (`ITerrain::PressSnow`, along the tyre's roll, wider for tracks, harder with load); `ADIWeatherFx`
  presses boot prints for every walking character out under the sky, every 72 cm. Fresh snow fills the
  tracks again a little at a time (32 rows a tick). The changed rectangles go to `RT_DISnowTracks`
  (RG8) with `UpdateTexture2D`. The sim reads the same cells: `SnowAt` gives `Packed`, the snow there is
  a quarter as deep and grips like packed snow, so a truck sinks less in a track than beside it.
- **Drifts**: every half second `ADIWeatherFx::WorkDrifts` works out, from the cover picture, the lee
  behind anything 40 cm or taller (up to eight times its height downwind, deepest at about twice) and a
  bank in front of it, over `WindDrift` (wind-stretched ridges and the ground's lee). Into
  `RT_DISnowCover` G for the materials and `SnowField().SetDrift` for the sim. Beyond about 30 m both use
  `WindDrift` alone (`SnowGround.h`, the same sums in HLSL). The wind's strength is (sway - 0.3) / 1.5 from
  the sky's wind; no new MPC parameters.
- **Boot prints in mud**: the mud byte darkens and glosses the ground while it is wet (`Wetness`).
- **Runoff**: no sheets of water run down surfaces (taken out 15 Dec 2026: they showed inside cabs). `NS_DIRunoff`
  pours streams off edges: where the cover picture drops 60 cm or more to the next cell (a roof's or a
  truck's edge), driven by `RoofWet` (rate `Pour * 2400`).
- **Checks**: `-DIRainTest`'s snow step presses a boot 3 m off and needs the depth there under 0.6 of what it was
  and `Packed` over 0.5, and the marks shown; storm and snow still need 60 fps.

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
- Console (host): `di.Weather <kind> [hours]`, `di.Clock <hour>`, `di.Date <day of year> [year]` (the leaves and sun follow it), `di.TimeScale <x>`, `di.Forecast`.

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

## One light budget (lighting plan "L4+ one picture", 18 Dec 2026)

beenster asked for the picture to be solved as a whole, not fault by fault. `Sim/Weather/LightBudget`
(`DILight::Budget`) works out each moment's light once, from the cloud as drawn (`TorqueSky::Sky`: the low and
middle layers' drawn cover and kinds, the high veil, thunder) and the sun and moon: the drawn cloud's optical
depth (per kind: cumulus 15, stratocumulus 18, stratus 20, nimbostratus 60, towering 80 and deeper with thunder,
altocumulus 5, altostratus 10, cirrus 0.4, cirrostratus 1.2), its diffuse transmission (two-stream, g 0.85), the
sun's beam where no drawn cloud shades it, the diffuse sky light, the light bounced between the ground (snow 0.8)
and the base, the base's, ground's and haze's luminance (cd/m2) and the light's colour and temperature.
`ADISky::GetLightBudget()` publishes it every frame and the sky's log line carries it. The lighting side sets the
sun and sky lights, the sky light's tint, white balance and exposure from it; the cloud material and the haze are
held to its base and haze luminance. `lightbudget_test` holds its rules over clear, broken, overcast, rain and
storm at noon, low sun, sunset, twilight and night, with and without snow: a base is never darker than the
ground it lights, shade is never black by day, overcast light is neutral (5500-8000 K), the closed deck's haze is
about as bright as its base, nothing jumps with cover, and the night floor (0.01 lux) holds.

The haze is lit from the budget too. This project runs with `r.SupportExpFogMatchesVolumetricFog=1`, so the
engine ignores the height fog's inscattering and directional colours and lights the fog with the sky
atmosphere's ambient term, a clear-sky LUT that knows no cloud (UE 5.8 HeightFogCommon.ush
ComputeInscatteringColor; FogRendering.cpp). `ADISky` sets `SkyAtmosphereAmbientContributionColorScale` to
`DILight::AmbientScale(Budget)`, the budget's diffuse light and colour over a clear sky's, so the haze under a
deck glows with the deck's light (no white band) and keeps the clear sky's glow on a fine day.


### Fog and sky light under the deck (21 Dec, rounds 19-21)
- With `r.SupportExpFogMatchesVolumetricFog` the height fog ignores FogInscatteringColor/DirectionalInscatteringColor (FogRendering.cpp:450-452); its glow is `(VolumetricFogEmissive + sky ambient x albedo) x (1 - T) + sun x phase x albedo`, and both lit terms carry the deck's beam cut and no cloud.
- ADISky now sets the atmosphere's HeightFogContribution to Budget.SunThrough (the fog's sunlit glow through the cloud on the sun's ray; `cloud.fog_sun_through`, `di.FogSunThrough`), dividing the ambient scale by it, and under a closing deck (the fill's gate) gives the fog the budget's haze as VolumetricFogEmissive (`cloud.fog_emissive_share`, `di.FogEmissive`) while the ambient fades out.
- The sky light under a filled deck is x `cloud.sky_light_under_fill` (0.28): its live capture of the fill gave the ground 3.2x the budget's light (round 21). `di.SkyLightTrim`, `di.HazeTrim`, `di.HazeDeckBack`, `di.AerialDeck` are measuring trims.
- SkyLuminanceFactor stays 1: it reaches only bare-sky pixels and drove dawn skies to clip.

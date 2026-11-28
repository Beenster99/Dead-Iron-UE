# Where the weather comes from

- **Dead Iron** (tartanski-cpu/Dead-Iron) at commit 64766a9, read from `reference/dead-iron-64766a9/`
  (never edited): `src/sim/weather.ts` ported to `Source/DeadIron/Sim/Weather/EstateWeather.*`.
  `weather_gold.ts` runs that file unchanged (in a temporary copy, with its region and terrain imports
  stubbed) to make `SimTest/Weather/data/dead_iron_weather_gold.json`.
- **torque-shed-ue** (Beenster99/torque-shed-ue) at commit 456b80e, copied, nothing changed there:
  - `Source/TorqueShedProto/Weather/{SkyModel,WeatherModel,NightSky,StormSky}.*` and `Fit/FitJson.*`
    to `Source/DeadIron/Sim/Weather/Torque/` (verbatim but for one include path);
  - their tests to `SimTest/Weather/{sky_test,weather_test}.cpp`;
  - `TorqueSky.cpp`, `TorqueWeatherFx.cpp` and `TorqueCloudGuard.cpp` to `Source/DeadIron/Weather/DISky`,
    `DIWeatherFx` and `DICloudGuard` (moved off torque's game state onto `ADIWeather`; see their headers);
  - the sky parts of `Tools/ue_build_level.py` and the rain sprite of `Tools/ue_build_spray.py` to `Tools/ue_build_weather.py`;
  - `Data/Sky/` (looks, presets, recorded days, cloud, cirrus and star textures; `Data/Sky/CREDITS.txt`).

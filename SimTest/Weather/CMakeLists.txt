# The weather (Source/DeadIron/Sim/Weather, Docs/Weather.md) [weather thread]:
#   weather_test  torque-shed-ue's weather model (copied as it is, Sim/Weather/Torque)
#   sky_test      torque-shed-ue's sky, night and storm models, against Data/Sky
#   estate_weather_test  Dead Iron's spells, wet ground and spate (Sim/Weather/EstateWeather), the estate's
#                 clock and sun, and the sky it gives
set(DI_TORQUE ${DI_SIM}/Weather/Torque)
di_sim_test(weather_test weather_test.cpp ${DI_TORQUE}/WeatherModel.cpp ${DI_TORQUE}/FitJson.cpp)
target_include_directories(weather_test PRIVATE ${DI_TORQUE})
di_sim_test(sky_test sky_test.cpp ${DI_TORQUE}/SkyModel.cpp ${DI_TORQUE}/StormSky.cpp ${DI_TORQUE}/NightSky.cpp
  ${DI_TORQUE}/WeatherModel.cpp ${DI_TORQUE}/FitJson.cpp)
target_include_directories(sky_test PRIVATE ${DI_TORQUE})
target_compile_definitions(sky_test PRIVATE TORQUE_SKY_DATA="${DI_REPO}/Data/Sky")
di_sim_test(estate_weather_test estate_weather_test.cpp ${DI_SIM}/Weather/EstateWeather.cpp
  ${DI_TORQUE}/SkyModel.cpp ${DI_TORQUE}/StormSky.cpp ${DI_TORQUE}/NightSky.cpp ${DI_TORQUE}/WeatherModel.cpp ${DI_TORQUE}/FitJson.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Vehicle/VehicleSpec.cpp ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp ${DI_SIM}/Vehicle/Truck.cpp)
#   precip_test   the falling rain and snow's cover picture, looks and gusts (Sim/Weather/Precip)
di_sim_test(precip_test precip_test.cpp ${DI_SIM}/Weather/Precip.cpp)
#   snow_test     cold, snow lying and thawing, drifts, grip on snow (Sim/Weather/Snow, Sim/Vehicle/SnowGround.h)
di_sim_test(snow_test snow_test.cpp ${DI_SIM}/Weather/Snow.cpp ${DI_SIM}/Weather/Precip.cpp ${DI_SIM}/Weather/EstateWeather.cpp
  ${DI_TORQUE}/SkyModel.cpp ${DI_TORQUE}/StormSky.cpp ${DI_TORQUE}/NightSky.cpp ${DI_TORQUE}/WeatherModel.cpp ${DI_TORQUE}/FitJson.cpp)
#   weather_field_test  one weather over the map: rain only under closed cloud, showers as drifting clouds,
#                 fronts' cloud ahead of their rain (Sim/Weather/WeatherField, lighting plan L4)
di_sim_test(weather_field_test weather_field_test.cpp ${DI_SIM}/Weather/WeatherField.cpp ${DI_SIM}/Weather/EstateWeather.cpp
  ${DI_TORQUE}/SkyModel.cpp ${DI_TORQUE}/StormSky.cpp ${DI_TORQUE}/NightSky.cpp ${DI_TORQUE}/WeatherModel.cpp ${DI_TORQUE}/FitJson.cpp)
#   weather_records_test  the map's real weather records (Sim/Weather/WeatherRecords, lighting plan L5): the
#                 estate's file reads, the calendar finds its hours, spells and regimes from them, a game
#                 month's mix matches the records'
di_sim_test(weather_records_test weather_records_test.cpp ${DI_SIM}/Weather/WeatherRecords.cpp ${DI_SIM}/Weather/WeatherField.cpp
  ${DI_SIM}/Weather/EstateWeather.cpp
  ${DI_TORQUE}/SkyModel.cpp ${DI_TORQUE}/StormSky.cpp ${DI_TORQUE}/NightSky.cpp ${DI_TORQUE}/WeatherModel.cpp ${DI_TORQUE}/FitJson.cpp)
#   weather_map_fast_test  the cloud's weather map painted fast (Sim/Weather/WeatherMapFast): the same bytes
#                 as torque-shed-ue's PaintWeatherMap, ~100x quicker (18 Dec: a 1.9 s game-thread hitch)
di_sim_test(weather_map_fast_test weather_map_fast_test.cpp ${DI_SIM}/Weather/WeatherMapFast.cpp
  ${DI_TORQUE}/SkyModel.cpp ${DI_TORQUE}/StormSky.cpp ${DI_TORQUE}/NightSky.cpp ${DI_TORQUE}/WeatherModel.cpp ${DI_TORQUE}/FitJson.cpp)
target_include_directories(weather_map_fast_test PRIVATE ${DI_SIM}/Weather ${DI_TORQUE})
#   lightbudget_test  one light budget per moment from the drawn cloud (Sim/Weather/LightBudget, plan "L4+
#                 one picture"): base never darker than the ground, shade never black, neutral overcast,
#                 the night floor, nothing jumps
di_sim_test(lightbudget_test lightbudget_test.cpp ${DI_SIM}/Weather/LightBudget.cpp
  ${DI_TORQUE}/SkyModel.cpp ${DI_TORQUE}/StormSky.cpp ${DI_TORQUE}/NightSky.cpp ${DI_TORQUE}/WeatherModel.cpp ${DI_TORQUE}/FitJson.cpp)
target_include_directories(lightbudget_test PRIVATE ${DI_SIM}/Weather ${DI_TORQUE})

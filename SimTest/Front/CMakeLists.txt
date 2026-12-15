# The front end's plain rules (Source/DeadIron/Sim/Front, Docs/Menus.md) [front end menus thread]:
#   front_test  day lengths and the clock's speed, the start date and hour as the weather's hours,
#               the weather presets, saved games' numbers, key binding clashes
set(DI_TORQUE ${DI_SIM}/Weather/Torque)
di_sim_test(front_test front_test.cpp ${DI_SIM}/Front/FrontRules.cpp ${DI_SIM}/Weather/EstateWeather.cpp
  ${DI_TORQUE}/SkyModel.cpp ${DI_TORQUE}/StormSky.cpp ${DI_TORQUE}/NightSky.cpp ${DI_TORQUE}/WeatherModel.cpp ${DI_TORQUE}/FitJson.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Vehicle/VehicleSpec.cpp ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp ${DI_SIM}/Vehicle/Truck.cpp)
target_include_directories(front_test PRIVATE ${DI_TORQUE})

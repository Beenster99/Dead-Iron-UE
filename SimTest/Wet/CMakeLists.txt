# Water's marks and water that changes (Source/DeadIron/Sim/Wet, Docs/Wet.md) [wetness thread]:
#   wet_test  the wet line, drying, washing and caked mud; wet tyre tracks; puddles in ruts; the
#             spate and the fords' danger, and a day of weather taking a ford from easy to impassable
di_sim_test(wet_test wet_test.cpp ${DI_SIM}/Wet/BodyWet.cpp ${DI_SIM}/Wet/WetTracks.cpp ${DI_SIM}/Wet/Spate.cpp
  ${DI_SIM}/Weather/EstateWeather.cpp ${DI_SIM}/Weather/Torque/SkyModel.cpp ${DI_SIM}/Weather/Torque/StormSky.cpp
  ${DI_SIM}/Weather/Torque/NightSky.cpp ${DI_SIM}/Weather/Torque/WeatherModel.cpp ${DI_SIM}/Weather/Torque/FitJson.cpp)
target_include_directories(wet_test PRIVATE ${DI_SIM}/Weather/Torque)
#   puddle_test  water that gathers in ruts: rain building up, standing level, spilling, soaking away, downhill
di_sim_test(puddle_test puddle_test.cpp ${DI_SIM}/Wet/PuddleWater.cpp ${DI_SIM}/Ground/DigMap.cpp)

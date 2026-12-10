# Closing the game loop, stage L0 (Source/DeadIron/Sim/Loop, Docs/Loop.md): a truck's history and its parts'
# tags (what is in each place, how far it is restored, saved and read back), and what a truck can do worked
# out from its fitted kit.
di_sim_test(loop_test loop_test.cpp ${DI_SIM}/Loop/History.cpp ${DI_SIM}/Loop/Capability.cpp ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp ${DI_SIM}/VehicleUpgrades/TruckCrane.cpp ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Workshop/PartsRegister.cpp)
# Stage L5 (Docs/Loop.md "Weather windows"): a wreck's window from the real weather and ground, the outlook,
# kit that widens it, frost in a bog, and a waiting wreck's ageing.
set(DI_TORQUE ${DI_SIM}/Weather/Torque)
di_sim_test(window_test window_test.cpp ${DI_SIM}/Loop/Window.cpp ${DI_SIM}/Loop/Capability.cpp ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp ${DI_SIM}/VehicleUpgrades/TruckCrane.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Weather/Snow.cpp ${DI_SIM}/Weather/Precip.cpp ${DI_SIM}/Weather/EstateWeather.cpp
  ${DI_TORQUE}/SkyModel.cpp ${DI_TORQUE}/StormSky.cpp ${DI_TORQUE}/NightSky.cpp ${DI_TORQUE}/WeatherModel.cpp ${DI_TORQUE}/FitJson.cpp)

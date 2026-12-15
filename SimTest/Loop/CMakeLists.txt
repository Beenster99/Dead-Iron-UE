# Closing the game loop, stage L0 (Source/DeadIron/Sim/Loop, Docs/Loop.md): a truck's history and its parts'
# tags (what is in each place, how far it is restored, saved and read back), and what a truck can do worked
# out from its fitted kit.
di_sim_test(loop_test loop_test.cpp ${DI_SIM}/Loop/History.cpp ${DI_SIM}/Loop/Capability.cpp ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp ${DI_SIM}/VehicleUpgrades/TruckCrane.cpp ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Workshop/PartsRegister.cpp)
# Stage L1 (Docs/Loop.md "Stage L1"): capability jobs dealt and refused, the own-restoration bonus, standing work.
di_sim_test(loop_l1_test earn_test.cpp ${DI_SIM}/Loop/Jobs.cpp ${DI_SIM}/Loop/Standing.cpp ${DI_SIM}/Loop/History.cpp ${DI_SIM}/Loop/Capability.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp ${DI_SIM}/VehicleUpgrades/TruckCrane.cpp ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Contracts/Contracts.cpp ${DI_SIM}/Director/Director.cpp ${DI_SIM}/Director/Sites.cpp ${DI_SIM}/Map/EstateGround.cpp
 ${DI_SIM}/Map/WornWays.cpp ${DI_SIM}/Foliage/EstateTrees.cpp)
# Stage L5 (Docs/Loop.md "Weather windows"): a wreck's window from the real weather and ground, the outlook,
# kit that widens it, frost in a bog, and a waiting wreck's ageing.
set(DI_TORQUE ${DI_SIM}/Weather/Torque)
di_sim_test(window_test window_test.cpp ${DI_SIM}/Loop/Window.cpp ${DI_SIM}/Loop/Capability.cpp ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp ${DI_SIM}/VehicleUpgrades/TruckCrane.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Weather/Snow.cpp ${DI_SIM}/Weather/Precip.cpp ${DI_SIM}/Weather/EstateWeather.cpp
  ${DI_TORQUE}/SkyModel.cpp ${DI_TORQUE}/StormSky.cpp ${DI_TORQUE}/NightSky.cpp ${DI_TORQUE}/WeatherModel.cpp ${DI_TORQUE}/FitJson.cpp)

# Stage L3, restore or break (Docs/RestoreOrBreak.md): scarce big parts by a kind's rarity, the survey's three-way
# verdict, the stores of salvaged parts and wants on the CB.
file(GLOB DI_L3_CONDITION ${DI_SIM}/Condition/*.cpp)
di_sim_test(restore_break_test restore_break_test.cpp ${DI_SIM}/Loop/Scarcity.cpp ${DI_SIM}/Loop/Verdict.cpp ${DI_SIM}/Loop/Stores.cpp ${DI_SIM}/Loop/Wants.cpp ${DI_SIM}/Loop/History.cpp ${DI_SIM}/Shop/Catalogue.cpp ${DI_SIM}/Shop/Supplies.cpp ${DI_SIM}/Shop/Trade.cpp ${DI_SIM}/Repair/Repair.cpp ${DI_SIM}/Wreck/Survey.cpp ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Workshop/PartsRegister.cpp ${DI_SIM}/Workshop/Finish.cpp ${DI_L3_CONDITION})

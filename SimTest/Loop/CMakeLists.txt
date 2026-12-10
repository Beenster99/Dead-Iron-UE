# Closing the game loop, stage L0 (Source/DeadIron/Sim/Loop, Docs/Loop.md): a truck's history and its parts'
# tags (what is in each place, how far it is restored, saved and read back), and what a truck can do worked
# out from its fitted kit.
di_sim_test(loop_test loop_test.cpp ${DI_SIM}/Loop/History.cpp ${DI_SIM}/Loop/Capability.cpp ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp ${DI_SIM}/VehicleUpgrades/TruckCrane.cpp ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Workshop/PartsRegister.cpp)
# Stage L1 (Docs/Loop.md "Stage L1"): capability jobs dealt and refused, the own-restoration bonus, standing work.
di_sim_test(loop_l1_test earn_test.cpp ${DI_SIM}/Loop/Jobs.cpp ${DI_SIM}/Loop/Standing.cpp ${DI_SIM}/Loop/History.cpp ${DI_SIM}/Loop/Capability.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp ${DI_SIM}/VehicleUpgrades/TruckCrane.cpp ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Contracts/Contracts.cpp ${DI_SIM}/Director/Director.cpp ${DI_SIM}/Director/Sites.cpp ${DI_SIM}/Map/EstateGround.cpp ${DI_SIM}/Foliage/EstateTrees.cpp)

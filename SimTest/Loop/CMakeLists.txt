# Closing the game loop, stage L0 (Source/DeadIron/Sim/Loop, Docs/Loop.md): a truck's history and its parts'
# tags (what is in each place, how far it is restored, saved and read back), and what a truck can do worked
# out from its fitted kit.
di_sim_test(loop_test loop_test.cpp ${DI_SIM}/Loop/History.cpp ${DI_SIM}/Loop/Capability.cpp ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp ${DI_SIM}/VehicleUpgrades/TruckCrane.cpp ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Workshop/PartsRegister.cpp)

# Vehicle upgrades (Source/DeadIron/Sim/VehicleUpgrades, Docs/VehicleUpgrades.md): every kind's fitting
# points, an upgrade refused where it is too big or heavy, a truck's numbers changing and changing back.
di_sim_test(vehicle_upgrades_test vehicle_upgrades_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp)

# Stage V2: engine, fuel, electrics and the wading kit, each against the same Ranger without it.
di_sim_test(engine_upgrades_test engine_upgrades_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Fix/FixSpec.cpp
  ${DI_SIM}/Fix/Faults.cpp
  ${DI_SIM}/Fix/Service.cpp
  ${DI_SIM}/Kit/Items.cpp)

# Recovery gear (stage V3): a heavier winch frees a bogged truck her own can't, an electric winch on her
# battery, plank mounts, a bullbar taking the knock that dents a bare bumper.
di_sim_test(recovery_gear_test recovery_gear_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/VehicleUpgrades/RecoveryGear.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Workshop/Glb.cpp
  ${DI_SIM}/Workshop/Finish.cpp
  ${DI_SIM}/Condition/RustField.cpp
  ${DI_SIM}/Condition/Damage.cpp
  ${DI_SIM}/Condition/Condition.cpp
  ${DI_SIM}/Condition/Filler.cpp
  ${DI_SIM}/Recovery/Recovery.cpp
  ${DI_SIM}/Recovery/RecoveryTuning.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Ground/DigMap.cpp)

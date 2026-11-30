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

# Stage V1, wheels and running gear: each tyre type on tarmac, in mud and up a hill against her own; twin
# rears in a bog; lift blocks over a rock; the locker, crawler box, overdrive, servo and exhaust brake.
di_sim_test(running_gear_test running_gear_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp)

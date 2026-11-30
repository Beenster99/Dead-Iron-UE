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

# Stage V4, cab, lights and air: the lamp sets' night reach against her headlamps, their load on her
# batteries, air horns and the compressor, the tyre pressure kit worked from a Ranger's seat.
di_sim_test(cab_kit_test cab_kit_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/VehicleUpgrades/Lamps.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/TruckSound/Layers.cpp
  ${DI_SIM}/Vehicle/Cab.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp)

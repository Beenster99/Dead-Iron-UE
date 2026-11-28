# The estate's ground (Source/DeadIron/Sim/Map, Data/Maps/Estate): the ground contract, the real
# place, the yard, tracks and burns, the weather's softening, and a truck driving out of the yard.
di_sim_test(map_test map_test.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp)

# Ride (Data/Sim/Vehicles suspension, Truck.cpp springs and their leaf packs' second stage): the bigger trucks ride soft on long
# travel, dive on the brakes and rock on a gear change, and still carry a load off their bump stops.
di_sim_test(ride_test ride_test.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp)

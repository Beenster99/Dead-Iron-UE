# Coasting (Sim/Ground/MudContact.h Give): a truck rolls on through a gear change's pause on a dry estate road
# (its packed soil, EstateGround::WaySoil), and mud still holds it back.
di_sim_test(coast_test coast_test.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp)

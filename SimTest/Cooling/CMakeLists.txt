# Cooling (Source/DeadIron/Sim/Vehicle/Engine.cpp "COOLING"): a healthy truck of every kind, worked hard, stays in
# the gauge's green; her cooling faults still boil her.
di_sim_test(cooling_test cooling_test.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp)

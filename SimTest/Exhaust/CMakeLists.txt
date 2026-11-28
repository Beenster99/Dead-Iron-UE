# Exhaust smoke, steam and heat haze (Source/DeadIron/Sim/Exhaust), on the real truck sim and engine
# model (Sim/Vehicle, Sim/Fix). Docs/Exhaust.md.
set(DI_EXHAUST
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Fix/FixSpec.cpp
  ${DI_SIM}/Fix/Faults.cpp
  ${DI_SIM}/Fix/Service.cpp
  ${DI_SIM}/Exhaust/Exhaust.cpp
  ${DI_SIM}/Exhaust/Plume.cpp)
di_sim_test(exhaust_test exhaust_test.cpp ${DI_EXHAUST})

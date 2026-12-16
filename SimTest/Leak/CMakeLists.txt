# Leaks you can see: drips from her leaks and the puddles they make (Source/DeadIron/Sim/Leak), on the
# real truck sim and fault dealing (Sim/Vehicle, Sim/Fix). Docs/Leaks.md.
set(DI_LEAK
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Fix/FixSpec.cpp
  ${DI_SIM}/Fix/Faults.cpp
  ${DI_SIM}/Fix/Service.cpp
  ${DI_SIM}/Leak/Puddles.cpp
  ${DI_SIM}/Leak/Drips.cpp)
di_sim_test(leak_test leak_test.cpp ${DI_LEAK})

# Oil you can trace (Docs/OilLeaks.md): her six oil leaks and their runs down her pieces.
di_sim_test(oil_leak_test oil_leak_test.cpp ${DI_LEAK} ${DI_SIM}/Leak/OilRuns.cpp)

# Oil you spray (Docs/OilLeaks.md "Oil you spray"): the oil can's spots on a part and their wet, dark, glossy look.
di_sim_test(oil_spot_test oil_spot_test.cpp ${DI_SIM}/Leak/OilSpots.cpp)

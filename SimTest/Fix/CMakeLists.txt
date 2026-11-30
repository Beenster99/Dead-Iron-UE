# Find, fix and start (Source/DeadIron/Sim/Fix) and the kit's things (Source/DeadIron/Sim/Kit): the
# yard's three starting faults found and fixed on the real truck sim, and the pack's rules. Docs/Fix.md.
set(DI_FIX
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Fix/FixSpec.cpp
  ${DI_SIM}/Fix/Faults.cpp
  ${DI_SIM}/Fix/Service.cpp
  ${DI_SIM}/Kit/Items.cpp)
di_sim_test(fix_test fix_test.cpp ${DI_FIX})
# Her hand levers outside the cab, as they are drawn turning (Fix/HandLevers).
di_sim_test(hand_levers_test hand_levers_test.cpp ${DI_SIM}/Fix/HandLevers.cpp ${DI_SIM}/Vehicle/SimJson.cpp)

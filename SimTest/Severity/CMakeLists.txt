# Recce and job classes (Source/DeadIron/Sim/Severity): Dead Iron's four classes of job worked out from
# the fault model and the parts gone, dealt onto trucks from a seed, and the scout's reports. Docs/Severity.md.
set(DI_SEVERITY
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Fix/FixSpec.cpp
  ${DI_SIM}/Fix/Faults.cpp
  ${DI_SIM}/Fix/Service.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Severity/Severity.cpp)
di_sim_test(severity_test severity_test.cpp ${DI_SEVERITY})

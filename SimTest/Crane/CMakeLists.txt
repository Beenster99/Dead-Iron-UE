# The engine crane's hydraulics and linkage (Source/DeadIron/Sim/Workshop/CraneRig), checked against
# the model's own numbers (Data/Crane/crane.json) and every truck's engine and gearbox. See Docs/Crane.md.
set(DI_CRANE
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Workshop/CraneRig.cpp)
di_sim_test(crane_test crane_test.cpp ${DI_CRANE})

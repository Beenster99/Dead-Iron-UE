# Taking trucks apart, and blasting, priming and painting their parts (Source/DeadIron/Sim/Workshop).
# Reads the real register and part meshes from Data/Vehicles. See Docs/Workshop.md.
set(DI_WORKSHOP
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Workshop/Finish.cpp
  ${DI_SIM}/Workshop/Coverage.cpp
  ${DI_SIM}/Workshop/WorkMap.cpp
  ${DI_SIM}/Workshop/FinePaint.cpp
  ${DI_SIM}/Workshop/Glb.cpp
  ${DI_SIM}/Condition/RustField.cpp
  ${DI_SIM}/Condition/Damage.cpp
  ${DI_SIM}/Condition/Condition.cpp
  ${DI_SIM}/Condition/Filler.cpp)
di_sim_test(workshop_test workshop_test.cpp ${DI_WORKSHOP})

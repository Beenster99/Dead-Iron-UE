# Flung mud and the mud coat on the trucks (Source/DeadIron/Sim/Mud, Tools/mud/coat.hlsl). See Docs/Mud.md.
di_sim_test(mud_test mud_test.cpp
  ${DI_SIM}/Mud/MudFling.cpp
  ${DI_SIM}/Mud/MudBody.cpp)

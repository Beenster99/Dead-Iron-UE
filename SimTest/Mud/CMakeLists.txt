# Flung mud and the mud coat on the trucks (Source/DeadIron/Sim/Mud, Tools/mud/coat.hlsl). See Docs/Mud.md.
di_sim_test(mud_test mud_test.cpp
  ${DI_SIM}/Mud/MudFling.cpp
  ${DI_SIM}/Mud/MudBody.cpp
  ${DI_SIM}/Mud/MudStuck.cpp
  ${DI_SIM}/Mud/MudClumps.cpp)
# (The mud's look's visual check, mud_look_test, went with the band-drawn mud it measured, 2026-12: the mud is
# only what NS_DIMudFling lays on her coat now, checked in the engine by Tools/mud_drive_test.ps1.)

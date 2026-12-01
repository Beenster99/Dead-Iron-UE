# Flung mud and the mud coat on the trucks (Source/DeadIron/Sim/Mud, Tools/mud/coat.hlsl). See Docs/Mud.md.
di_sim_test(mud_test mud_test.cpp
  ${DI_SIM}/Mud/MudFling.cpp
  ${DI_SIM}/Mud/MudBody.cpp)
# The mud's look (Tools/mud/mud_look.hlsl, mud_tint.hlsl, Tools/wet/tyre_wet.hlsl) rendered and measured: the visual check.
di_sim_test(mud_look_test mud_look_test.cpp)

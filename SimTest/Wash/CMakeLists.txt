# The pressure washer (Source/DeadIron/Sim/Wash, Docs/Washer.md): washer.json read, the jet washing where it is
# aimed on a muddy truck's wash map, her bands following, the 80 % mark finishing her, the water jet's particles
# and mist (Sim/Rooms/Jet), the coat scrubbed where the jet hits and the mud it knocks off falling (Sim/Mud), and
# the machine on the generators and the wall (Sim/Lights/Power).
di_sim_test(wash_test wash_test.cpp
  ${DI_SIM}/Wash/Wash.cpp
  ${DI_SIM}/Wet/BodyWet.cpp
  ${DI_SIM}/Rooms/Jet.cpp
  ${DI_SIM}/Mud/MudBody.cpp
  ${DI_SIM}/Mud/MudFling.cpp
  ${DI_SIM}/Lights/Power.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

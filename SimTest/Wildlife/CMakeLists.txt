# The map's wildlife (Source/DeadIron/Sim/Wildlife, environment plan E7, Docs/Wildlife.md): the estate's homes read, every
# kind keeps its distance from people (none drawn nearer than its fade), the deer bolt, the grouse flush and drop out of
# sight, the birds of prey stay up, the midges come on still summer evenings, and two machines see the same.
di_sim_test(wildlife_test wildlife_test.cpp
  ${DI_SIM}/Wildlife/Wildlife.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

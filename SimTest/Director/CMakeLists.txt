# The job director and the CB radio (Source/DeadIron/Sim/Director, Sim/Radio, Data/Director, Data/Radio):
# places found from the real estate's ground and reachable from the yard, dealt from a seed the same on
# every machine and after a save, call-ins whose wedges hold the truck and narrow with each call back, and the paper map they are drawn on.
# Docs/Director.md.
di_sim_test(director_test director_test.cpp
  ${DI_SIM}/Director/Sites.cpp
  ${DI_SIM}/Director/Director.cpp
  ${DI_SIM}/Radio/CallIn.cpp
  ${DI_SIM}/Chart/PaperMap.cpp
  ${DI_SIM}/Chart/MapLayers.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp
  ${DI_SIM}/Foliage/EstateTrees.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

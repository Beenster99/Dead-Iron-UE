# The estate's trees and ground plants (Source/DeadIron/Sim/Foliage, Data/Maps/Estate/Trees and Foliage):
# that they load, stand on the ground as drawn and off the ways, that the trucks meet the trunks, and
# that the plants scatter the same on every machine and without seams.
di_sim_test(foliage_test foliage_test.cpp
  ${DI_SIM}/Foliage/EstateTrees.cpp
  ${DI_SIM}/Foliage/GroundCover.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

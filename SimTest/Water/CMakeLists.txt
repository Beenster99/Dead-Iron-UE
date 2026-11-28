# The water contract (Source/DeadIron/Sim/Water): the estate's water at its six fords, dry and in spate,
# the burns' current, the lochs and the sea, and the ripples.
di_sim_test(water_test water_test.cpp
  ${DI_SIM}/Water/EstateWater.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)
di_sim_test(ripple_test ripple_test.cpp ${DI_SIM}/Water/RippleField.cpp)
di_sim_test(spray_test spray_test.cpp ${DI_SIM}/Water/Spray.cpp)

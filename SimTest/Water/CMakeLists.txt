# The water contract (Source/DeadIron/Sim/Water): the estate's water at its six fords, dry and in spate,
# the burns' current, the lochs and the sea, the ripples, the spray and the water's sounds.
di_sim_test(water_test water_test.cpp
  ${DI_SIM}/Water/EstateWater.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)
di_sim_test(ripple_test ripple_test.cpp ${DI_SIM}/Water/RippleField.cpp)
di_sim_test(spray_test spray_test.cpp ${DI_SIM}/Water/Spray.cpp)
di_sim_test(water_voice_test water_voice_test.cpp ${DI_SIM}/Water/WaterVoice.cpp ${DI_SIM}/Water/WaterRecorded.cpp
  ${DI_SIM}/TruckSound/Pieces.cpp ${DI_SIM}/TruckSound/Ground.cpp ${DI_SIM}/Vehicle/SimJson.cpp)

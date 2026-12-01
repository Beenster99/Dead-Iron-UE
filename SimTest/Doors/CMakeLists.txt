# Her doors from her seats and her rear doors' hinges (Docs/CabDoors.md): every kind's doors are met by a
# look from the driver's (and passenger's) eye within reach, and every rear door or tailgate swings.
di_sim_test(door_test door_test.cpp
  ${DI_SIM}/Vehicle/Cab.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/Glb.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp)

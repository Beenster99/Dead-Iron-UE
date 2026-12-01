# Special machines' faults (fault-finding stage D5, Sim/Fix/MachineRules.h): the Thane's tracks, winches
# and their power take-off, cranes and legs, trailers and fitted upgrades, each dealt, found by its clue,
# mended with its spare, and the board's machines chart worked through (Data/Diagnosis/machines.json).
di_sim_test(machines_test machines_test.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Vehicle/TrackRun.cpp
  ${DI_SIM}/Ground/DigMap.cpp
  ${DI_SIM}/Fix/FixSpec.cpp
  ${DI_SIM}/Fix/Faults.cpp
  ${DI_SIM}/Fix/Service.cpp
  ${DI_SIM}/Recovery/Recovery.cpp
  ${DI_SIM}/Recovery/RecoveryTuning.cpp)

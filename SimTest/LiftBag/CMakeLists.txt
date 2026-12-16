# The lifting bag (Source/DeadIron/Sim/Recovery/LiftBag): a rolled truck stood back up by her own exhaust or the
# foot pump, on the truck sim. See Docs/Recovery.md "The lifting bag".
di_sim_test(liftbag_test liftbag_test.cpp
  ${DI_SIM}/Recovery/LiftBag.cpp
  ${DI_SIM}/Recovery/Recovery.cpp
  ${DI_SIM}/Recovery/RecoveryTuning.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Ground/DigMap.cpp)

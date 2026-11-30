# Recovery (Source/DeadIron/Sim/Recovery: the winch, towing, the kinetic rope, the strap and block,
# planks and the shovel) against traces recorded from Dead Iron's own TypeScript sim (data/traces,
# Tools/recovery_sim), on the truck sim's proving ground. See Docs/Recovery.md.
di_sim_test(recovery_test recovery_test.cpp
  ${DI_SIM}/Recovery/Recovery.cpp
  ${DI_SIM}/Recovery/RecoveryTuning.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Ground/DigMap.cpp)
# The winch hook's shape: a real forged hook (Sim/Recovery/HookShape).
di_sim_test(hook_shape_test hook_shape_test.cpp ${DI_SIM}/Recovery/HookShape.cpp)

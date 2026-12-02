# Pushing a vehicle by hand (Source/DeadIron/Sim/Push): the rules (handbrake, one for a small vehicle,
# two for a big one, the place's share), and the shoves on the truck sim on a shed's floor and on soft
# grass. See Docs/Push.md.
set(DI_PUSH
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Push/Push.cpp)
di_sim_test(push_test push_test.cpp ${DI_PUSH})

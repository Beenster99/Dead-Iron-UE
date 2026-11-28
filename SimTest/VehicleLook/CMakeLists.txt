# The trucks' looks (Source/DeadIron/Sim/VehicleLook, Tools/vehicle_look): the tyre squash rules, and
# the tyre shader run on the Ranger's real tyre (Data/Vehicles). See Docs/VehicleLook.md.
di_sim_test(vehicle_look_test vehicle_look_test.cpp
  ${DI_SIM}/VehicleLook/TyreSquash.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/Glb.cpp)

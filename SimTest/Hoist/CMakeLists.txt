# The shed's overhead hoist (Source/DeadIron/Sim/Hoist): its trolley and chain, the limiter, the hook's
# swing, and a Ranger lifted by her front bumper and whole by a four-leg sling with the truck sim on flat
# ground; a Drover too heavy for it. See Docs/Hoist.md.
set(DI_HOIST
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Hoist/Hoist.cpp)
di_sim_test(hoist_test hoist_test.cpp ${DI_HOIST})

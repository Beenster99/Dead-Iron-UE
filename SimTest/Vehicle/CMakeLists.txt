# The truck sim (Source/DeadIron/Sim/Vehicle) against driving traces recorded from Dead Iron's own
# TypeScript sim (data/traces, Tools/vehicle_sim). See Docs/VehicleSim.md.
set(DI_VEHICLE
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Vehicle/TrackRun.cpp
  ${DI_SIM}/Ground/DigMap.cpp)
di_sim_test(vehicle_test vehicle_test.cpp ${DI_VEHICLE})
di_sim_test(wading_test wading_test.cpp ${DI_VEHICLE})
di_sim_test(plugs_test plugs_test.cpp ${DI_VEHICLE})
di_sim_test(tracks_test tracks_test.cpp ${DI_VEHICLE})
di_sim_test(external_body_test external_body_test.cpp ${DI_VEHICLE})

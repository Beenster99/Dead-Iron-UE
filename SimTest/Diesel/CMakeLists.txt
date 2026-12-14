# The Scout's diesel conversion (Docs/DieselConversion.md): the parts register's rules for an engine that goes
# in instead of her own and the parts for its fuel (Sim/Workshop/PartsRegister), her tuning with the engine in
# her (Sim/Vehicle/EngineSwap) driving the truck sim, and the parts book selling it.
file(GLOB DI_DIESEL_CONDITION ${DI_SIM}/Condition/*.cpp)
di_sim_test(diesel_test diesel_test.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/EngineSwap.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Ground/DigMap.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Workshop/Finish.cpp
  ${DI_SIM}/Shop/Catalogue.cpp ${DI_SIM}/Loop/Scarcity.cpp
  ${DI_SIM}/Shop/Supplies.cpp
  ${DI_SIM}/Shop/Trade.cpp
  ${DI_SIM}/Repair/Repair.cpp
  ${DI_DIESEL_CONDITION})

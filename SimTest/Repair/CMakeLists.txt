# Dent and bend repair (Source/DeadIron/Sim/Repair, Docs/Repair.md): dents tapped out on a real Ranger
# door, bends pulled straight by the winch, jack, bench press and portable ram, a bent track rod pulling
# her steering in the truck sim until straightened, and what straight parts are worth.
di_sim_test(repair_test repair_test.cpp
  ${DI_SIM}/Repair/Repair.cpp
  ${DI_SIM}/Condition/RustField.cpp
  ${DI_SIM}/Condition/Damage.cpp
  ${DI_SIM}/Condition/Condition.cpp
  ${DI_SIM}/Condition/Filler.cpp
  ${DI_SIM}/Workshop/Finish.cpp
  ${DI_SIM}/Workshop/Glb.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Ground/DigMap.cpp)

# V3 vehicles (Source/DeadIron/Sim/V3, Docs/V3.md): the pilot variants read from the real Data/V3/pilot.json, their
# line on the shed's board, and the A/B baseline: a variant with its layers off drives bit for bit as its base kind.
di_sim_test(v3_test v3_test.cpp
  ${DI_SIM}/V3/Pilot.cpp
  ${DI_SIM}/V3/Research.cpp
  ${DI_SIM}/Shed/Orders.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Vehicle/TrackRun.cpp
  ${DI_SIM}/Ground/DigMap.cpp)
# M3: the workbook's Core faults against the game's own fault model on the real Surveyor sim (Sim/V3/Mechanics).
di_sim_test(v3_mech_test v3_mech_test.cpp
  ${DI_SIM}/V3/Arrival.cpp
  ${DI_SIM}/V3/Research.cpp
  ${DI_SIM}/V3/Mechanics.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Fix/FixSpec.cpp
  ${DI_SIM}/Fix/Faults.cpp
  ${DI_SIM}/Fix/Service.cpp
  ${DI_SIM}/Kit/Items.cpp
  ${DI_SIM}/Front/TruckSave.cpp
  ${DI_SIM}/Condition/RustField.cpp
  ${DI_SIM}/Condition/Damage.cpp
  ${DI_SIM}/Condition/Condition.cpp
  ${DI_SIM}/Condition/Filler.cpp
  ${DI_SIM}/Workshop/Finish.cpp
  ${DI_SIM}/Workshop/Glb.cpp)
# M4b: the pilot's engine loops (Data/V3/audio.json, Data/Sounds/V3), their equal-power share of the revs, two heads and wander.
di_sim_test(v3_audio_test v3_audio_test.cpp
  ${DI_SIM}/V3/EngineBed.cpp
  ${DI_SIM}/TruckSound/Pieces.cpp
  ${DI_SIM}/TruckSound/Ground.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

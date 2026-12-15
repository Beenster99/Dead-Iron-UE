# Engine plan E4-E6 (Docs/Clutch.md, Docs/Starting.md): gear changes with a real pause, the player's clutch (button and
# pedal: stalling, grinding, bump starts) and starting by feel (pumping the pedal, flooding, clearing it).
di_sim_test(clutch_test clutch_test.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/TrackRun.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp)

# Every truck's engine from the person's own recordings (Sim/TruckSound/RecordedEngine, Data/Sounds/Engines,
# Tools/sound/make_recorded_engines.py): the plan read from the real engines.json, every kind covered, the files there,
# louder up the revs, deeper for bigger engines, cranks by battery, catches by temperature.
di_sim_test(recorded_engine_test recorded_engine_test.cpp
  ${DI_SIM}/TruckSound/RecordedEngine.cpp
  ${DI_SIM}/V3/EngineBed.cpp
  ${DI_SIM}/TruckSound/Pieces.cpp
  ${DI_SIM}/TruckSound/Ground.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

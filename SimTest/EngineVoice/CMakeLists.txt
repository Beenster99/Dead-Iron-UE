# Every truck's engine from the person's own recordings (Sim/TruckSound/RecordedEngine, Data/Sounds/Engines,
# Tools/sound/make_recorded_engines.py): the plan read from the real engines.json, every kind covered, the files there,
# louder up the revs, deeper for bigger engines, cranks by battery, catches by temperature.
di_sim_test(recorded_engine_test recorded_engine_test.cpp
  ${DI_SIM}/TruckSound/RecordedEngine.cpp
  ${DI_SIM}/V3/EngineBed.cpp
  ${DI_SIM}/TruckSound/Pieces.cpp
  ${DI_SIM}/TruckSound/Ground.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)
# The granular engine (engine plan E2/E3, Sim/TruckSound/Granular, Tools/sound/engine_extract.py): a bank of real engine
# cycles played at any revs, and THE SWEEP TEST: every bank swept from its slowest to its fastest and back, failing if the
# loudness jumps anywhere or a cycle is stretched more than 10 % between its truck's idle and governed top.
di_sim_test(granular_test granular_test.cpp
  ${DI_SIM}/TruckSound/Granular.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)
# The engine voice (15 Dec 2026, Sim/TruckSound/EngineVoice, Tools/sound/make_voice.py): the whole engine sound made live
# from the model's numbers, recorded firings or simulated loops. On the rev counter, louder with revs, bass, the starter
# only while cranking, every truck and every start its own. engine_voice_render writes previews.
di_sim_test(engine_voice_test engine_voice_test.cpp
  ${DI_SIM}/TruckSound/EngineVoice.cpp
  ${DI_SIM}/TruckSound/Granular.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

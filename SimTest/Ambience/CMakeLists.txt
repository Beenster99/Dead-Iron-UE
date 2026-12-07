# The world's own sound (Source/DeadIron/Sim/Ambience, Docs/Sound.md): the wind, the trees, the rain and the
# birds are never silent when they should be heard, follow the weather, and are cheap enough.
di_sim_test(nature_sound_test nature_sound_test.cpp ${DI_SIM}/Ambience/Nature.cpp ${DI_SIM}/Ambience/NatureRecorded.cpp
  ${DI_SIM}/TruckSound/Pieces.cpp ${DI_SIM}/TruckSound/Ground.cpp ${DI_SIM}/Vehicle/SimJson.cpp)

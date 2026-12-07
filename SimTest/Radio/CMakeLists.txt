# The workshop radio's decoder (Source/DeadIron/Sim/Radio/RadioStream, minimp3): an Icecast MP3 stream fed in
# odd-sized pieces comes out as the right sound with its song titles, and dropping a station never waits.
di_sim_test(radio_stream_test radio_stream_test.cpp ${DI_SIM}/Radio/RadioStream.cpp)

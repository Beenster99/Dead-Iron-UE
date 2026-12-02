# A truck's own sounds (Source/DeadIron/Sim/TruckSound, Docs/Sound.md): her engine's pipes, the smaller noises of her
# engine bay and tools, and the ground, springs and body under her, all as Dead Iron computes them, never silent when
# they should be heard, and the recorded creaks and hits read from the shipped Data/Sounds/DeadIron.
di_sim_test(truck_sound_test truck_sound_test.cpp
  ${DI_SIM}/TruckSound/Pipes.cpp
  ${DI_SIM}/TruckSound/Layers.cpp
  ${DI_SIM}/TruckSound/Ground.cpp
  ${DI_SIM}/TruckSound/Pieces.cpp
  ${DI_SIM}/TruckSound/Reach.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

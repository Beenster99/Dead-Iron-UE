# Smooth driving on screen (Source/DeadIron/Sim/Smooth, Docs/Smooth.md): the fixed tick drawn between its
# steps, and the chase camera's lag, checked frame by frame at speed with uneven frames.
di_sim_test(smooth_test smooth_test.cpp
  ${DI_SIM}/Smooth/Smooth.cpp)

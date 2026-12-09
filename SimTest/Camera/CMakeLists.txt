# How the player's head moves (Source/DeadIron/Sim/Camera, Docs/Camera.md): the cab head's inertia, the
# walk's bob and landing, the chase camera's speed feel and the shakes' scales, at uneven frame rates.
di_sim_test(camera_test camera_test.cpp
  ${DI_SIM}/Camera/HeadMotion.cpp)

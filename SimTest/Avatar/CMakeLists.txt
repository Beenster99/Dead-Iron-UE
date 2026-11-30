# The player avatar's pose in code (Source/DeadIron/Sim/Avatar, Data/Avatar/avatar.json): walking, crouching,
# looking, hands to targets, and a driver's hands and feet in every kind's seat. Docs/Avatar.md.
di_sim_test(avatar_test avatar_test.cpp
  ${DI_SIM}/Avatar/AvatarBody.cpp
  ${DI_SIM}/Avatar/AvatarPose.cpp
  ${DI_SIM}/Avatar/CabHands.cpp
  ${DI_SIM}/Vehicle/Cab.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/Glb.cpp)

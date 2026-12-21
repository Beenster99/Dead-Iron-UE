# The player avatar's pose in code (Source/DeadIron/Sim/Avatar, Data/Avatar/avatar.json): walking, crouching,
# looking, hands to targets, and a driver's hands and feet in every kind's seat. Docs/Avatar.md.
di_sim_test(avatar_test avatar_test.cpp
  ${DI_SIM}/Avatar/AvatarBody.cpp
  ${DI_SIM}/Avatar/AvatarPose.cpp
  ${DI_SIM}/Avatar/CabHands.cpp
  ${DI_SIM}/Vehicle/Cab.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/Glb.cpp)

# Every hand tool in the player's hand (Data/Tools/tools.json holds, each tool's real model): the fingers
# curled round its handle, the thumb the other way, nothing through it. Docs/Avatar.md "Tool grips".
di_sim_test(grip_test grip_test.cpp
  ${DI_SIM}/Avatar/AvatarBody.cpp
  ${DI_SIM}/Avatar/AvatarPose.cpp
  ${DI_SIM}/Avatar/ToolGrip.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/Glb.cpp)

# The thrown rider: the avatar as a ragdoll made in code (falls, tumbles, slides and rests on the ground, bones their
# own lengths). Docs/Bikes.md "Rider and crashes (M3)".
di_sim_test(ragdoll_test ragdoll_test.cpp
  ${DI_SIM}/Avatar/AvatarBody.cpp
  ${DI_SIM}/Avatar/AvatarPose.cpp
  ${DI_SIM}/Avatar/Ragdoll.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/Glb.cpp)

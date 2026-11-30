# Lying on your back and the creeper (Source/DeadIron/Sim/Lie, Docs/Lie.md): the keys, the avatar laid on
# the floor and on a creeper (Data/Avatar/avatar.json), the creeper's model, upgrade, layout and gear kind,
# the key binding and the help.
di_sim_test(lie_test lie_test.cpp
  ${DI_SIM}/Lie/Lie.cpp
  ${DI_SIM}/Avatar/AvatarBody.cpp
  ${DI_SIM}/Avatar/AvatarPose.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

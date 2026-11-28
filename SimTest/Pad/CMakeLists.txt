# The controller (Source/DeadIron/Sim/Pad, Docs/Controller.md) [controller thread]:
#   pad_test  Dead Iron's stick and trigger shaping, its button layout (no clashes, every ported button
#             in the F1 topic Data/Help/Topics/controller.md, the game's default pad bindings in Game/DIKeys.cpp)
di_sim_test(pad_test pad_test.cpp ${DI_SIM}/Pad/PadLayout.cpp)

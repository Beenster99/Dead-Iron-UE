# The controller (Source/DeadIron/Sim/Pad, Docs/Controller.md) [controller thread]:
#   pad_test  Dead Iron's stick and trigger shaping, its button layout (no clashes, every ported button
#             in the F1 topic Data/Help/Topics/controller.md, the game's default pad bindings in Game/DIKeys.cpp)
di_sim_test(pad_test pad_test.cpp ${DI_SIM}/Pad/PadLayout.cpp)
#   sony_pad_test  a DualSense's and a DualShock 4's input reports (USB and Bluetooth) read as an Xbox pad's
di_sim_test(sony_pad_test sony_pad_test.cpp ${DI_SIM}/Pad/PlayStationPad.cpp)

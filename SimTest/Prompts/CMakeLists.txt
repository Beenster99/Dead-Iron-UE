# The prompts (Source/DeadIron/Sim/Prompts, Docs/Prompts.md) [prompts thread]:
#   prompt_test  each prompt's keys and buttons for the device in use: tokens and the old keyboard names
#                read back to their actions, Xbox and PlayStation names, LB combos, rebinds, on foot and
#                in the seat, and every prompt in Source/ shown on a pad with no mouse words left in it
di_sim_test(prompt_test prompt_test.cpp ${DI_SIM}/Prompts/PromptText.cpp ${DI_SIM}/Prompts/PromptPick.cpp ${DI_SIM}/Pad/PadLayout.cpp)

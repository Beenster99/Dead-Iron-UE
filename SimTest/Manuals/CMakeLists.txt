# The workshop manuals on the shed's shelf (Source/DeadIron/Sim/Manuals): page spreads, turning, the search,
# and every real book in Data/Manuals read as the game reads it; each job page's "Remove first" list and the
# fixing points on its picture checked against the game's own teardown rules (Sim/Manuals/Removal.h and
# Sim/Workshop/PartsRegister). Docs/Manuals.md.
di_sim_test(manual_test manual_test.cpp ${DI_SIM}/Manuals/Manual.cpp ${DI_SIM}/Manuals/Removal.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp ${DI_SIM}/Vehicle/SimJson.cpp)

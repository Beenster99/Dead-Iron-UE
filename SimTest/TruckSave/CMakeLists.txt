# A truck's lasting state as a saved game's text (Source/DeadIron/Sim/Front/TruckSave, Docs/Menus.md
# "Saved games"): every field written comes back as it went (0.13.0: continuing a game deleted the trucks).
di_sim_test(truck_save_test truck_save_test.cpp
  ${DI_SIM}/Front/TruckSave.cpp
  ${DI_SIM}/Condition/RustField.cpp
  ${DI_SIM}/Condition/Damage.cpp
  ${DI_SIM}/Condition/Condition.cpp
  ${DI_SIM}/Condition/Filler.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/Finish.cpp
  ${DI_SIM}/Workshop/Glb.cpp)

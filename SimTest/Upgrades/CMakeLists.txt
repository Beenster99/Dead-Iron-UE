# The shed's upgrades (Source/DeadIron/Sim/Upgrades): the real catalogue reads and holds together, buying
# follows the rules, the save round-trips, and the props the layout tags are the catalogue's. Docs/Upgrades.md.
di_sim_test(upgrades_test upgrades_test.cpp ${DI_SIM}/Upgrades/Upgrades.cpp ${DI_SIM}/Vehicle/SimJson.cpp)
# The fourth wall's roller doors (Source/DeadIron/Sim/Upgrades/RollerDoor): they meet on the barn's own
# column, go up and down in their time, never come down on anything, and stop trucks only when down.
di_sim_test(roller_door_test roller_door_test.cpp ${DI_SIM}/Upgrades/RollerDoor.cpp)

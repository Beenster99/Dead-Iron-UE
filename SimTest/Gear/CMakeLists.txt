# Moving things by hand (Source/DeadIron/Sim/Gear, Docs/Gear.md): Data/Gear/gear.json read, the put-down
# square's reach, pushing.
di_sim_test(gear_test gear_test.cpp ${DI_SIM}/Gear/Gear.cpp ${DI_SIM}/Vehicle/SimJson.cpp)
# Putting things in a truck and on her roof (Sim/Gear/LoadSpace).
di_sim_test(load_space_test load_space_test.cpp ${DI_SIM}/Gear/LoadSpace.cpp ${DI_SIM}/Vehicle/SimJson.cpp)

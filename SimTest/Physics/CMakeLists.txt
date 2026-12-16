# What loose things are made of and the ropes' sums (Source/DeadIron/Sim/Physics, Docs/Physics.md), against
# Data/Physics and Data/Gear.
di_sim_test(physics_data_test physics_data_test.cpp ${DI_SIM}/Physics/PhysicsData.cpp ${DI_SIM}/Gear/Gear.cpp ${DI_SIM}/Kit/Items.cpp ${DI_SIM}/Vehicle/SimJson.cpp)
# Breakage and floating of loose things (Sim/Physics/Breakage, Float; Docs/Physics.md): what a knock does to each kind
# of thing by Data/Physics/breakage.json, and what floats, drifts or sinks by floating.json.
di_sim_test(breakage_float_test breakage_float_test.cpp ${DI_SIM}/Physics/Breakage.cpp ${DI_SIM}/Physics/Float.cpp ${DI_SIM}/Physics/PhysicsData.cpp ${DI_SIM}/Kit/Items.cpp ${DI_SIM}/Vehicle/SimJson.cpp)

# The dig map and ruts (Source/DeadIron/Sim/Ground): golden data from Dead Iron's dig.ts, its own
# rules, the wire, and its cost. Golden data is remade by make_golden.mjs (see its header).
di_sim_test(ground_test ground_test.cpp ${DI_SIM}/Ground/DigMap.cpp ${DI_SIM}/Ground/DigWire.cpp)

# The portable work lights (Source/DeadIron/Sim/Lights, Docs/Lights.md): Data/Lights/lights.json and
# placed.json read, the 60 fps budget, and pushing, sliding and tilting.
di_sim_test(lights_test lights_test.cpp ${DI_SIM}/Lights/WorkLights.cpp ${DI_SIM}/Vehicle/SimJson.cpp)

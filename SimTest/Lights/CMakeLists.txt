# The portable work lights (Source/DeadIron/Sim/Lights, Docs/Lights.md): Data/Lights/lights.json and
# placed.json read, the 60 fps budget, pushing, sliding and tilting, and power (the shed's sockets, the generator).
di_sim_test(lights_test lights_test.cpp ${DI_SIM}/Lights/WorkLights.cpp ${DI_SIM}/Lights/Power.cpp ${DI_SIM}/Vehicle/SimJson.cpp)

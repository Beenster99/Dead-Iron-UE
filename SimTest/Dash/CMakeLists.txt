# The cab's dials and the driving HUD (Source/DeadIron/Sim/Dash, Data/Dash/dash.json): what the needles read,
# the faces painted, each kind's dials on her dash and seen from her seat, the HUD's line. Docs/Dash.md.
di_sim_test(dash_test dash_test.cpp
  ${DI_SIM}/Dash/CabGrip.cpp
  ${DI_SIM}/Dash/Dash.cpp
  ${DI_SIM}/Dash/Levers.cpp
  ${DI_SIM}/Vehicle/Cab.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/Glb.cpp)

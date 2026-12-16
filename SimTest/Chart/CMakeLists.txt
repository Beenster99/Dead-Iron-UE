# The paper map's grid references and ruler (Source/DeadIron/Sim/Chart/Grid, Docs/Director.md "Grid
# references and the ruler"): the estate's real National Grid squares, references to 100 m and 10 m,
# the line spacing as you zoom, bearings and the ruler's lengths, and every shipped pack naming its origin.
di_sim_test(chart_grid_test chart_grid_test.cpp
  ${DI_SIM}/Chart/Grid.cpp
  ${DI_SIM}/Map/MapPicker.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

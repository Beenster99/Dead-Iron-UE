# The driving seat (Source/DeadIron/Sim/Vehicle/Cab, Data/Vehicles/cabs.json): each kind's driver's eye
# stands inside her cab clear of her models, and every cab control is seen and clicked from it. Docs/CabView.md.
di_sim_test(cab_test cab_test.cpp
  ${DI_SIM}/Vehicle/Cab.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/Glb.cpp)

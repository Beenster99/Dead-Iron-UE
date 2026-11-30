# A truck as a new game stands her (Docs/NewTruck.md): every part that isn't an add-on on her and drawn,
# and no body panel exported as lamp glass. Reads the real export in Data/Vehicles.
di_sim_test(new_truck_test new_truck_test.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Workshop/Glb.cpp)

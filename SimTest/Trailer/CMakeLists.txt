# The towable box trailer: the hitch (Source/DeadIron/Sim/Vehicle/Hitch), driven with the truck sim on
# flat ground behind a Scout and a Ranger, and the trailer's parts stripped and put back with the
# workshop's register. See Docs/Trailer.md.
set(DI_TRAILER
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/Hitch.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp)
di_sim_test(trailer_test trailer_test.cpp ${DI_TRAILER})

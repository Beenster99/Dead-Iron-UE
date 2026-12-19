# The motorbikes (Docs/Bikes.md): Torque Shed's riding sim brought across (Source/DeadIron/Sim/Bike), a bike's
# riding numbers from Data/Bikes, and riding it on an outside body as Chaos does.
set(DI_BIKE ${DI_SIM}/Bike/BikeSim.cpp ${DI_SIM}/Bike/BikeSpec.cpp ${DI_SIM}/Bike/TyreModel.cpp ${DI_SIM}/Bike/BikeContacts.cpp ${DI_SIM}/Bike/BikeHeat.cpp ${DI_SIM}/Bike/BikeData.cpp ${DI_SIM}/Vehicle/SimJson.cpp)
di_sim_test(bike_ride_test bike_ride_test.cpp ${DI_BIKE})

# Off-road (motorbikes M1, Docs/Bikes.md "Off-road"): the knobblies on soft ground through the trucks' own wheel in
# the mud (Sim/Bike/BikeSoil, Sim/Ground/MudContact.h), ruts, water and the drowned engine, standing on the pegs,
# the roost (Sim/Mud/MudFling, the trucks' thrown mud) and skids.
di_sim_test(bike_dirt_test bike_dirt_test.cpp ${DI_BIKE} ${DI_SIM}/Bike/BikeSoil.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Ground/DigMap.cpp ${DI_SIM}/Ground/DigWire.cpp ${DI_SIM}/Ground/RutWindow.cpp
  ${DI_SIM}/Mud/MudFling.cpp)

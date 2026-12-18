# The motorbikes (Docs/Bikes.md): Torque Shed's riding sim brought across (Source/DeadIron/Sim/Bike), a bike's
# riding numbers from Data/Bikes, and riding it on an outside body as Chaos does.
set(DI_BIKE ${DI_SIM}/Bike/BikeSim.cpp ${DI_SIM}/Bike/BikeSpec.cpp ${DI_SIM}/Bike/TyreModel.cpp ${DI_SIM}/Bike/BikeContacts.cpp ${DI_SIM}/Bike/BikeHeat.cpp ${DI_SIM}/Bike/BikeData.cpp ${DI_SIM}/Vehicle/SimJson.cpp)
di_sim_test(bike_ride_test bike_ride_test.cpp ${DI_BIKE})

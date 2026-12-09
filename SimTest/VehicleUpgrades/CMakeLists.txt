# Vehicle upgrades (Source/DeadIron/Sim/VehicleUpgrades, Docs/VehicleUpgrades.md): every kind's fitting
# points, an upgrade refused where it is too big or heavy, a truck's numbers changing and changing back.
di_sim_test(vehicle_upgrades_test vehicle_upgrades_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp)
# Stage V2: engine, fuel, electrics and the wading kit, each against the same Ranger without it.
di_sim_test(engine_upgrades_test engine_upgrades_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Fix/FixSpec.cpp
  ${DI_SIM}/Fix/Faults.cpp
  ${DI_SIM}/Fix/Service.cpp
  ${DI_SIM}/Kit/Items.cpp)

# Stage V1, wheels and running gear: each tyre type on tarmac, in mud and up a hill against her own; twin
# rears in a bog; lift blocks over a rock; the locker, crawler box, overdrive, servo and exhaust brake.
di_sim_test(running_gear_test running_gear_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp)

# Recovery gear (stage V3): a heavier winch frees a bogged truck her own can't, an electric winch on her
# battery, plank mounts, a bullbar taking the knock that dents a bare bumper.
di_sim_test(recovery_gear_test recovery_gear_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/VehicleUpgrades/RecoveryGear.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Workshop/Glb.cpp
  ${DI_SIM}/Workshop/Finish.cpp
  ${DI_SIM}/Condition/RustField.cpp
  ${DI_SIM}/Condition/Damage.cpp
  ${DI_SIM}/Condition/Condition.cpp
  ${DI_SIM}/Condition/Filler.cpp
  ${DI_SIM}/Recovery/Recovery.cpp
  ${DI_SIM}/Recovery/RecoveryTuning.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Ground/DigMap.cpp)

# Stage V4, cab, lights and air: the lamp sets' night reach against her headlamps, their load on her
# batteries, air horns and the compressor, the tyre pressure kit worked from a Ranger's seat.
di_sim_test(cab_kit_test cab_kit_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/VehicleUpgrades/Lamps.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/TruckSound/Layers.cpp
  ${DI_SIM}/TruckSound/Pieces.cpp
  ${DI_SIM}/TruckSound/Ground.cpp
  ${DI_SIM}/Vehicle/Cab.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Ground/DigMap.cpp)

# Stage V4 part 2, the cab's comforts: the tilt, oil temperature and wading gauges on every kind, her oil
# heating with work, the heater and demister, her glass misting and clearing, the wireless set's bearing.
di_sim_test(cab_comforts_test cab_comforts_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/VehicleUpgrades/CabMist.cpp
  ${DI_SIM}/Dash/Dash.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Vehicle/Cab.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Vehicle/GridTerrain.cpp
  ${DI_SIM}/Ground/DigMap.cpp)

# Stage V5 part C, ground, crew and workshop kits: the dozer blade levelling a churned track a Ranger then
# drives, the recovery spade holding against a winch's pull, the roll cage, a tilt's higher load, the
# spotlight ring and searchlight, the parts store and the workshop fit-out's room on the floor.
di_sim_test(role_kits_test role_kits_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/VehicleUpgrades/GroundKit.cpp
  ${DI_SIM}/VehicleUpgrades/RecoveryGear.cpp
  ${DI_SIM}/VehicleUpgrades/Lamps.cpp
  ${DI_SIM}/Cargo/Cargo.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Ground/DigMap.cpp)

# Stage V5, cranes and lifting: every crane, boom, set of legs and counterweight on the trucks it is
# for; a Ranger's loading crane lifts her engine at 3 m with her legs down and not without; her lean.
di_sim_test(truck_crane_test truck_crane_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/VehicleUpgrades/TruckCrane.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Ground/DigMap.cpp)

# The economy (grew out of stage V6's career test, 9 Dec 2026): 1980 prices that agree with each other, the
# Economy setting's three levels, a book on each level (start money, pay, rent, saved), every upgrade sold
# from a contract tier, what each contract needs on sale by its tier, and scripted careers from the start's
# Scout to the whole fleet for players who buy, restore or buy runners, on every level.
di_sim_test(economy_test economy_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/VehicleUpgrades/Career.cpp
  ${DI_SIM}/Contracts/Contracts.cpp
  ${DI_SIM}/Contracts/Economy.cpp
  ${DI_SIM}/Upgrades/Upgrades.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

# V6: the build sheet reads every upgrade in words, and a truck's state (sound, worn, idle for want of another).
di_sim_test(build_sheet_test build_sheet_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/VehicleUpgrades/BuildSheet.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

# Stage V5: wide tracks on the Thane, against her bare tracks on soft ground.
di_sim_test(wide_tracks_test wide_tracks_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Ground/DigMap.cpp)

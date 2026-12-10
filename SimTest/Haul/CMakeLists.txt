# Hauling (Source/DeadIron/Sim/Haul, Docs/Haul.md): a dead truck winched up the Carrier's ramps and carried,
# and the vehicle upgrades' hauling kits (V5) that change her deck.
di_sim_test(deck_test deck_test.cpp
  ${DI_SIM}/Haul/Deck.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/Recovery/Recovery.cpp
  ${DI_SIM}/Recovery/RecoveryTuning.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Ground/DigMap.cpp)
# The towing kits (V5): underlift, winch bar, tow pack, heavy drawbar, trailer air brakes, ballast.
di_sim_test(tow_test tow_test.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Vehicle/Hitch.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Ground/DigMap.cpp)
# The Cromarty Sixty low trailer (V5): coupled and towed, her deck and winch, the extra axle, steering dolly
# and loading winch.
di_sim_test(sixty_test sixty_test.cpp
  ${DI_SIM}/Haul/Deck.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/Recovery/Recovery.cpp
  ${DI_SIM}/Recovery/RecoveryTuning.cpp
  ${DI_SIM}/Vehicle/Hitch.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Ground/DigMap.cpp)
# The Carradale car transporter: a tilt-bed car trailer on a ball hitch, towed by a Scout or a Wayfarer; driven
# on, strapped down by its wheels, its hand winch.
di_sim_test(cartrailer_test cartrailer_test.cpp
  ${DI_SIM}/Haul/Deck.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp
  ${DI_SIM}/Recovery/Recovery.cpp
  ${DI_SIM}/Recovery/RecoveryTuning.cpp
  ${DI_SIM}/Vehicle/Hitch.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Vehicle/JackPlaces.cpp
  ${DI_SIM}/Ground/DigMap.cpp)

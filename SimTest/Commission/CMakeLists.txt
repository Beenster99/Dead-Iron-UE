# Closing the game loop, stage L2 (Source/DeadIron/Sim/Loop/Commission, Docs/Loop.md "Stage L2"): customer
# commissions on the real data (Data/Loop/commissions.json): dealing, the brief checked against a truck, the
# price and late pay (never lost), what the customer says is short, the save, leads for the director, and the
# rig's way out of the yard.
file(GLOB DI_COMMISSION_CONDITION ${DI_SIM}/Condition/*.cpp)
di_sim_test(commission_test commission_test.cpp
  ${DI_SIM}/Loop/Commission.cpp ${DI_SIM}/Loop/Capability.cpp
  ${DI_SIM}/VehicleUpgrades/VehicleUpgrades.cpp ${DI_SIM}/VehicleUpgrades/TruckCrane.cpp
  ${DI_SIM}/Contracts/Contracts.cpp ${DI_SIM}/Contracts/Economy.cpp
  ${DI_SIM}/Director/Director.cpp ${DI_SIM}/Director/Sites.cpp
  ${DI_SIM}/Workshop/Finish.cpp ${DI_SIM}/Repair/Repair.cpp ${DI_COMMISSION_CONDITION}
  ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Workshop/PartsRegister.cpp)

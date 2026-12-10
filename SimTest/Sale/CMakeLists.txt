# Selling a whole truck and loose parts (Source/DeadIron/Sim/Shop/TruckSale, Trade): a truck's value by its
# real condition, and that buying and selling back never pays (Docs/Shop.md "Selling a truck").
file(GLOB DI_SALE_CONDITION ${DI_SIM}/Condition/*.cpp)
di_sim_test(sale_test sale_test.cpp ${DI_SIM}/Shop/TruckSale.cpp ${DI_SIM}/Shop/Catalogue.cpp ${DI_SIM}/Loop/Scarcity.cpp ${DI_SIM}/Shop/Supplies.cpp ${DI_SIM}/Shop/Trade.cpp ${DI_SIM}/Repair/Repair.cpp ${DI_SIM}/Wreck/Survey.cpp ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Workshop/PartsRegister.cpp ${DI_SIM}/Workshop/Finish.cpp ${DI_SALE_CONDITION})

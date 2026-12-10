# The Shed Shop's catalogue (Source/DeadIron/Sim/Shop): built from the real vehicle, kit and shop data,
# every part of every vehicle is in it with a model, a weight and a price. Docs/Shop.md.
# (The workshop's register and palette are checked against, so its sources and the condition rules they
# use come too: all of Sim/Condition, so a file added there doesn't break this.)
file(GLOB DI_SHOP_CONDITION ${DI_SIM}/Condition/*.cpp)
di_sim_test(shop_test shop_test.cpp ${DI_SIM}/Shop/Catalogue.cpp ${DI_SIM}/Loop/Scarcity.cpp ${DI_SIM}/Shop/Supplies.cpp ${DI_SIM}/Shop/Trade.cpp ${DI_SIM}/Repair/Repair.cpp ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Workshop/PartsRegister.cpp ${DI_SIM}/Workshop/Finish.cpp ${DI_SHOP_CONDITION})

# The Shed Shop's catalogue (Source/DeadIron/Sim/Shop): built from the real vehicle, kit and shop data,
# every part of every vehicle is in it with a model, a weight and a price. Docs/Shop.md.
di_sim_test(shop_test shop_test.cpp ${DI_SIM}/Shop/Catalogue.cpp ${DI_SIM}/Vehicle/SimJson.cpp ${DI_SIM}/Workshop/PartsRegister.cpp ${DI_SIM}/Workshop/Finish.cpp ${DI_SIM}/Condition/RustField.cpp ${DI_SIM}/Condition/Damage.cpp ${DI_SIM}/Condition/Condition.cpp)

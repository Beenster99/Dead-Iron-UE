# Contracts (Source/DeadIron/Sim/Contracts): offers, the two clocks, pay, the purse, reputation and
# tiers, saving, and the real Data/Contracts files. Docs/Contracts.md.
di_sim_test(contracts_test contracts_test.cpp ${DI_SIM}/Contracts/Contracts.cpp ${DI_SIM}/Contracts/Fixed.cpp ${DI_SIM}/Contracts/Pinboard.cpp ${DI_SIM}/Vehicle/SimJson.cpp)

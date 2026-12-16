# The scrap skip and Mr Hughes's skip lorry (Source/DeadIron/Sim/Scrap, Docs/Scrap.md): skip.json read, scrap paid by
# weight at the price list's rate, what the skip takes, the lift's geometry (the skip clears the lorry and lands on its
# bed), the lorry's run (smooth, clear of the shed and everything in the yard), and the models agreeing with skip.json.
di_sim_test(scrap_test scrap_test.cpp ${DI_SIM}/Scrap/Skip.cpp ${DI_SIM}/Vehicle/SimJson.cpp)

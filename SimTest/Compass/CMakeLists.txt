# The hand compass (Source/DeadIron/Sim/Compass, Docs/Ping.md): hold K, on foot or driving, the compass comes up in
# the left hand, its card swinging to north. The swing, the raise, where it is held in view, the key, the models and the help.
di_sim_test(compass_test compass_test.cpp
  ${DI_SIM}/Compass/HandCompass.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

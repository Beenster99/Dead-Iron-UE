# The despatcher on the CB (Source/DeadIron/Sim/Radio/Despatcher, CBVoice; Data/Radio/despatcher.json;
# Docs/Despatcher.md): every job type has a fact sheet, no sheet can hold the hidden fault, "am I close?"
# gets a true answer, the scripted replies and the checks on the AI's, the CB filter. Typed questions stand
# in for the microphone.
di_sim_test(despatcher_test despatcher_test.cpp
  ${DI_SIM}/Radio/Despatcher.cpp
  ${DI_SIM}/Radio/CBVoice.cpp
  ${DI_SIM}/Radio/CallIn.cpp
  ${DI_SIM}/Director/Director.cpp
  ${DI_SIM}/Director/Sites.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

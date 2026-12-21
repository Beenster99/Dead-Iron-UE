# Wrecks that are hard to find, and surveying them (Source/DeadIron/Sim/Wreck, Data/Wreck, the director's
# rumouredWreck lies, a call-in taken in a cab given from there): Docs/Wreck.md.
di_sim_test(wreck_test wreck_test.cpp
  ${DI_SIM}/Wreck/Wreck.cpp
  ${DI_SIM}/Wreck/Survey.cpp
  ${DI_SIM}/Director/Sites.cpp
  ${DI_SIM}/Director/Director.cpp
  ${DI_SIM}/Radio/CallIn.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

# The job sheet a survey makes (motorbikes plan M6, Docs/Wreck.md "The job sheet"): carry, winch, kit and the way in
# for a wreck, from the real fleet's tuning over made-up ground.
di_sim_test(job_sheet_test job_sheet_test.cpp
  ${DI_SIM}/Wreck/JobSheet.cpp
  ${DI_SIM}/Wreck/Wreck.cpp
  ${DI_SIM}/Workshop/PartsRegister.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

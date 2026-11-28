# The blast and paint rooms joined to the shed (Source/DeadIron/Sim/Rooms): the rooms, their hooks,
# their air, their rules for a job, the jets' particles. Reads Data/Rooms/rooms.json. See Docs/Rooms.md.
di_sim_test(rooms_test rooms_test.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/Finish.cpp
  ${DI_SIM}/Rooms/Rooms.cpp
  ${DI_SIM}/Rooms/Jet.cpp
  ${DI_SIM}/Condition/RustField.cpp
  ${DI_SIM}/Condition/Damage.cpp
  ${DI_SIM}/Condition/Condition.cpp
  ${DI_SIM}/Condition/Filler.cpp)

# Welding steel plates over rust holes (Source/DeadIron/Sim/Weld, Docs/Weld.md): weld.json read, a real door's
# holes found where the paint material draws them, a plate shaped to the hole pointed at, welded round its
# edges, plate after plate until the door is sound; and the welder on the generators (Sim/Lights/Power).
di_sim_test(weld_test weld_test.cpp
  ${DI_SIM}/Weld/Plate.cpp
  ${DI_SIM}/Weld/Drape.cpp
  ${DI_SIM}/Lights/Power.cpp
  ${DI_SIM}/Condition/RustField.cpp
  ${DI_SIM}/Condition/Damage.cpp
  ${DI_SIM}/Condition/Condition.cpp
  ${DI_SIM}/Condition/Filler.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/Finish.cpp
  ${DI_SIM}/Workshop/Glb.cpp)

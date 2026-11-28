# A part's condition (Source/DeadIron/Sim/Condition, Tools/vehicle_look/rust.hlsl): Dead Iron's rust
# field (rules and shader agree), where rust starts on the real parts, holes, knocks from hits, dents
# pressed into a mesh, chips and how blasting, primer and paint treat them. See Docs/Condition.md.
di_sim_test(condition_test condition_test.cpp
  ${DI_SIM}/Condition/RustField.cpp
  ${DI_SIM}/Condition/Damage.cpp
  ${DI_SIM}/Condition/Condition.cpp
  ${DI_SIM}/Condition/Filler.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Workshop/Finish.cpp
  ${DI_SIM}/Workshop/Glb.cpp)
target_include_directories(condition_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../VehicleLook)

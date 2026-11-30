# Carrying parts (Source/DeadIron/Sim/Cargo): parts off trucks laid on a truck's bed or the box trailer's
# floor where they fit, slid forward, stacked and nested, settling when one is taken from under, and their
# weight where they lie. Docs/Cargo.md.
set(DI_CARGO
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Cargo/Cargo.cpp)
di_sim_test(cargo_test cargo_test.cpp ${DI_CARGO})

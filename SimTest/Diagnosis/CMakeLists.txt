# The fault-finding board (Source/DeadIron/Sim/Diagnosis): the charts in Data/Diagnosis, a job card's
# logic, the test bench and its observers, and the solver that must find every fault on every kind.
# Docs/Diagnosis.md "The fault-finding board". Each fault area keeps its observers in its own file below.
set(DI_DIAG
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Fix/FixSpec.cpp
  ${DI_SIM}/Fix/Faults.cpp
  ${DI_SIM}/Fix/Service.cpp
  ${DI_SIM}/Fix/Diagnosis.cpp
  ${DI_SIM}/Diagnosis/Chart.cpp
  ${DI_SIM}/Diagnosis/Board.cpp
  ${DI_SIM}/Diagnosis/Flow.cpp
  ${DI_SIM}/Diagnosis/FlowFace.cpp
  ${DI_SIM}/Diagnosis/Recorder.cpp
  ${DI_SIM}/Diagnosis/Bench.cpp
  ${DI_SIM}/Diagnosis/ObserveCore.cpp
  ${DI_SIM}/Diagnosis/ObserveLeaks.cpp
  ${DI_SIM}/Leak/OilRuns.cpp
  ${DI_SIM}/Diagnosis/ObserveEngine.cpp
  ${DI_SIM}/Diagnosis/ObserveRunning.cpp
  ${DI_SIM}/Diagnosis/ObserveMachines.cpp)
di_sim_test(solver_test solver_test.cpp ${DI_DIAG})
di_sim_test(engine_chart_test engine_chart_test.cpp ${DI_DIAG})
di_sim_test(board_test board_test.cpp ${DI_DIAG})
di_sim_test(recorder_test recorder_test.cpp ${DI_DIAG} ${DI_SIM}/Prompts/PromptPick.cpp)
di_sim_test(several_test several_test.cpp ${DI_DIAG})
di_sim_test(flow_test flow_test.cpp ${DI_DIAG})
# The listening rod heard (the person, 16 Dec 2026): held on a part, that spot's noises up close and her engine dulled
# (Sim/TruckSound/Listen).
di_sim_test(listen_test listen_test.cpp ${DI_DIAG} ${DI_SIM}/TruckSound/Listen.cpp ${DI_SIM}/TruckSound/FaultLayers.cpp ${DI_SIM}/TruckSound/Pieces.cpp ${DI_SIM}/TruckSound/Ground.cpp ${DI_SIM}/TruckSound/Pipes.cpp)

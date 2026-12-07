# Find, fix and start (Source/DeadIron/Sim/Fix) and the kit's things (Source/DeadIron/Sim/Kit): the
# yard's three starting faults found and fixed on the real truck sim, and the pack's rules. Docs/Fix.md.
set(DI_FIX
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp
  ${DI_SIM}/Fix/FixSpec.cpp
  ${DI_SIM}/Fix/Faults.cpp
  ${DI_SIM}/Fix/Service.cpp
  ${DI_SIM}/Kit/Items.cpp)
di_sim_test(fix_test fix_test.cpp ${DI_FIX})
# Her hand levers outside the cab, as they are drawn turning (Fix/HandLevers).
di_sim_test(hand_levers_test hand_levers_test.cpp ${DI_SIM}/Fix/HandLevers.cpp ${DI_SIM}/Vehicle/SimJson.cpp)
# Diagnosis: every fault's player diagnosis, the help's "Diagnosing faults" topics, and the cheat page
# "What's wrong with her?" for real dealt trucks (Fix/Diagnosis, read by the game's help parser).
di_sim_test(diagnosis_test diagnosis_test.cpp ${DI_FIX} ${DI_SIM}/Fix/Diagnosis.cpp ${DI_SIM}/Help/Help.cpp)
# Oil changes and coolant flushes: her oil and coolant wearing, what worn ones do to her, the sump plug and
# the radiator's tap draining her, and every kind's plug and points (Fix/Drain, Docs/Fix.md).
di_sim_test(drain_test drain_test.cpp ${DI_FIX} ${DI_SIM}/Fix/Drain.cpp)
# D4 running gear faults (Docs/RunningGear.md): each dealt on several kinds, found by what she does, put right.
di_sim_test(gear_faults_test gear_faults_test.cpp ${DI_FIX})
# The engine's faults as heard (D3, Docs/EngineFaults.md "Sounds"): layers over her own sounds, adding nothing on a
# sound truck.
di_sim_test(fault_sound_test fault_sound_test.cpp ${DI_FIX} ${DI_SIM}/TruckSound/FaultLayers.cpp ${DI_SIM}/TruckSound/Pieces.cpp ${DI_SIM}/TruckSound/Ground.cpp ${DI_SIM}/TruckSound/Pipes.cpp)
# Her dipstick as drawn (Fix/Dipstick): drawn out, held up to be read, the oil on it against its notches.
di_sim_test(dipstick_test dipstick_test.cpp ${DI_SIM}/Fix/Dipstick.cpp ${DI_SIM}/Kit/Fluids.cpp)
# Her battery locker as drawn (Fix/Locker): the batteries fit every kind's, the terminals in sight, the door
# swinging down clear of the ground, the multimeter's screen reading what it's on, the Blender models' sizes.
di_sim_test(locker_test locker_test.cpp ${DI_SIM}/Fix/Locker.cpp ${DI_SIM}/Vehicle/SimJson.cpp)

// The running gear's readings for the fault-finding board (Docs/RunningGear.md, Data/Diagnosis/running.json):
// small classifiers from what a player's test shows to the answer on the card, shared by the solver's
// observers (ObserveRunning.cpp) and the game's recorder (D2) when the real test is done. Plain C++17.
#pragma once

namespace DeadIronDiagnosis
{
// The multimeter on her batteries with her running fast: "charging" (her charging volts), "some" (part of
// the way up from her batteries' own), "none" (her batteries' own or less), "high" (well over).
const char* ChargeAnswer(double Volts, double RestVolts, double ChargeVolts);
// Her headlamps switched on: "bright", "dim", "one-dark", "both-dark".
const char* LampsAnswer(bool bLeft, bool bRight, double Bright);
// The clutch's stall test (top gear, brakes hard on, throttle down): "holds" (the revs are pulled down or
// she stalls) or "slips" (they rise past twice her idle).
const char* StallAnswer(bool bRunning, double Rpm, double IdleRpm);
// A level plug (gearbox or axle) or the brake fluid reservoir: "full" or "low" (how full 0..1).
const char* LevelAnswer(double Level);
// The brake pedal pushed (0 firm .. 1 to the floor): "firm", "spongy", "sinks".
const char* PedalAnswer(double Travel);
} // namespace DeadIronDiagnosis

// The oil leaks' readings for the fault-finding board (Docs/OilLeaks.md, Data/Diagnosis/leaks.json): small
// pure classifiers the solver's observers (ObserveLeaks.cpp) and the game's recorder (D2) both call, so the
// board and its proof read a test the same way. Plain C++17, no Unreal types.
#pragma once

#include <string>

namespace DeadIronDiagnosis
{
// "highest-wet": the highest part wet with fresh oil after a clean and a run (Sim/Leak OilRuns HighestFresh:
// the piece's id, "" for none): "dry", "rocker-cover", "head-joint", "oil-filter", "sump" (its joint or
// its plug), "bellhousing" (the rear seal's, behind the engine), "engine" (anything else on her block).
const char* HighestWetAnswer(const std::string& Part);
// "drip-where": where oil drops fall under her, from the strongest drip: "none", "sump-plug" (straight
// under the plug), "engine" (off her engine or sump's edges), "bellhousing" (behind the engine).
const char* DripWhereAnswer(double PlugLitresPerHour, double EngineLitresPerHour, double BellhousingLitresPerHour);
// "cap-sludge": under her radiator cap (SystemsState::OilInCoolant): "clean" or "sludge".
const char* SludgeAnswer(double OilInCoolant);
} // namespace DeadIronDiagnosis

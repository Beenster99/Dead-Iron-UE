// V3 M6 (Docs/V3.md): how the pilot is found when it arrives. With its `mech` switch on, a pilot ordered in any
// condition but new comes with more than the condition's own fault: extra faults from the research workbook's Core,
// dealt as the game's own faults (Data/V3/fault_map.json), so several things are wrong at once and the player has
// to tell their symptoms apart. A runner gets only faults that leave it running (a runner must still run); one
// that won't start can get any. Data/V3/arrival.json says how many and which keep it running; SimTest/V3 proves
// each "runner" fault really does. Plain C++17, no Unreal.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "V3/Mechanics.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronV3
{
struct Arrival
{
	int RunnerExtra = 1;     // extra faults on a runner (a rough runner, a stood truck)
	int NonStarterExtra = 2; // extra faults on one that won't start (or a wreck)
	std::vector<std::string> Runner;  // research ids whose game fault leaves the pilot starting and running
};

// {"runner_extra", "nonstarter_extra", "runner": ["F023", ...]}. Every runner id must be mapped to a built game
// fault in M; problems go to Errors and leave it out.
Arrival ReadArrival(const DeadIronSim::Json& J, const FaultMap& M, std::vector<std::string>* Errors = nullptr);

// The game faults to deal on top of what she already has (Has, game ids): from the runner list for a runner, from
// every built Core fault otherwise; each a different game fault, not one she has, and one Fits says her kind can
// have. R gives 0..1.
std::vector<std::string> PickArrival(const Arrival& A, const FaultMap& M, bool bRunner, const std::vector<std::string>& Has,
	const std::function<bool(const std::string&)>& Fits, const std::function<double()>& R);
} // namespace DeadIronV3

// V3 M6 (Docs/V3.md): how the pilot is found when it arrives. With its `mech` switch on, a pilot ordered in any
// condition but new comes with more than the condition's own fault: extra faults from the research workbook's Core,
// dealt as the game's own faults (Data/V3/fault_map.json), so several things are wrong at once and the player has
// to tell their symptoms apart. A runner gets only faults that leave it running (a runner must still run); one
// that won't start can get any. Data/V3/arrival.json says how many and which keep it running; SimTest/V3 proves
// each "runner" fault really does. Plain C++17, no Unreal.
#pragma once

#include <functional>
#include <map>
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

// (V3 M9) A found wreck's story: which of the workbook's wreck profiles (Research::Wrecks) a wreck lying this way
// (Sim/Wreck lie names: barn, trees, buried, sections, fire, flood) may be. Data/V3/wrecks.json.
struct WreckStories
{
	int PoolLow = 1, PoolHigh = 2;   // pool faults dealt for a Low risk story, for any other
	std::map<std::string, std::vector<std::pair<std::string, double>>> ByLie;   // lie -> [story id, weight]
};
// {"pool_low", "pool_high", "lies": {"barn": [["W01", 1], ...]}}. A story R doesn't have, a weight not over 0 or
// an unknown lie goes to Errors and is left out.
WreckStories ReadWreckStories(const DeadIronSim::Json& J, const Research& R, std::vector<std::string>* Errors = nullptr);
// The story of a wreck lying Lie, from U (0..1, the deal's own luck so every machine agrees): nullptr for a lie
// with none.
const Wreck* PickWreck(const WreckStories& W, const Research& R, const std::string& Lie, double U);
// The game faults its story deals on top of what she has (Has): every built fault of its fixed list, then its
// pool's count of the built pool faults, each a different one, each one Fits says her kind can have.
std::vector<std::string> WreckFaults(const WreckStories& W, const Wreck& Story, const FaultMap& M, const std::vector<std::string>& Has,
	const std::function<bool(const std::string&)>& Fits, const std::function<double()>& R);
} // namespace DeadIronV3

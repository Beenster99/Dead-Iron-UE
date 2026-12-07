// V3 MECHANICS CORE (Docs/V3.md, milestone M3): the research workbook's Core faults against the game's own fault
// model, and the workbook's output keys derived from what a truck has.
//
// The game's rule stays: a fault is a real state on a part and the truck sim makes every symptom (Sim/Fix/Faults).
// Data/V3/fault_map.json names, for each Core fault, the existing game fault that plays it, or a new one still to be
// built as a real cause. The output keys (CrankTorque, FuelSupply, OilPressure, ...) are a read-only summary of the
// faults she has, gated by load and cold, for the V3 sound and the A/B logs; nothing feeds them back into the drive,
// so there is no second damage loop. Plain C++17, no Unreal.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "V3/Research.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronV3
{
struct FaultLink
{
	std::string Research;   // "F001"
	std::string Game;       // the game's fault that plays it ("flatBatteries"), or empty: not built yet
	bool bNear = false;     // plays it closely rather than exactly
	std::string New;        // the id it will have when built ("failedInjectionPump")
	std::string Plan;       // what it will do
};

struct FaultMap
{
	std::map<std::string, FaultLink> Links;   // by research id

	// From Data/V3/fault_map.json ({"faults": {"F001": {"game"|"new", "fit", "plan"}}}). Every key must be a fault
	// of R and Core; each entry needs exactly one of "game" or "new". Problems go to Errors.
	bool Read(const DeadIronSim::Json& J, const Research& R, std::vector<std::string>* Errors = nullptr);
	const FaultLink* Find(const std::string& ResearchId) const;
	// The research faults a set of the game's faults stand for (each game fault to every research fault it plays).
	std::vector<std::string> ResearchOf(const std::vector<std::string>& GameFaults) const;
	// The game's faults a set of research faults are dealt as (empty for one not built yet), each once.
	std::vector<std::string> GameOf(const std::vector<std::string>& ResearchFaults, std::vector<std::string>* NotBuilt = nullptr) const;
};

// What gates a fault's effect right now.
struct Context
{
	bool bUnderLoad = false;
	bool bCold = false;
};

// Every output key at its healthy value, then each active research fault whose gate is open sets its key: the
// lowest wins for a MIN key, the highest for a MAX key (the workbook's "Combine active faults").
std::map<std::string, double> Outputs(const Research& R, const std::vector<std::string>& Active, const Context& C);
} // namespace DeadIronV3

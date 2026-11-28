// The contracts a map always has on its noticeboard (Data/Contracts/<map>_board.json), and what the
// board charges for a vehicle (Data/Contracts/prices.json). Plain C++; Docs/Contracts.md.
#pragma once

#include "Contracts/Contracts.h"

#include <map>
#include <string>
#include <vector>

namespace DeadIronContracts
{
// A fixed card: an offer whose one goal is a recovery job of the map being done (Recovery's own check:
// on her wheels, stopped, at the job's goal). Job is the recovery job's key ("bogged", "edge", "hill").
struct FixedCard
{
	std::string Job;
	Offer What;
};
// The custom goal's key a fixed card carries (Goal.Kind "custom", Goal.Arg this, Goal.Who the job's key).
inline const char* RecoveryJobKey() { return "recoveryJob"; }
// Reads the cards, each started from its type's row (tier, pay, clocks) and then its own words.
// A card whose type isn't in Types is left out and named in Skipped.
std::vector<FixedCard> ReadFixed(const DeadIronSim::Json& J, const std::vector<TypeDef>& Types, std::vector<std::string>* Skipped = nullptr);

// What the board charges.
struct Prices
{
	bool bFirstFree = true;
	int Other = 0;
	std::map<std::string, int> Kinds;
	static Prices Read(const DeadIronSim::Json& J);
	int Of(const std::string& Kind) const;
};
// What ordering a kind costs now: nothing for the first truck of a game when bFirstFree (trailers and
// the crane never count as the first truck).
int PriceNow(const Prices& P, const std::string& Kind, bool bIsTruck, bool bHadFreeTruck);
// The Award id that marks the free truck as used in a Book.
inline const char* FreeTruckId() { return "freeTruck"; }
} // namespace DeadIronContracts

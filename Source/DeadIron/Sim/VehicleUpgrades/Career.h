// The vehicle upgrades' balance (Docs/VehicleUpgrades.md "Balance and paths", plan stage V6), plain C++.
//
// A scripted career: a team with the start's Scout and the Economy level's start money works the contracts open to it and
// buys down a list (Data/VehicleUpgrades/career.json `fleet`: trucks from the noticeboard, upgrades from
// the parts book) as soon as each is affordable and on sale. An upgrade is on sale from its contract tier
// (Upgrade::Tier); a truck always is. Each stretch of work is the average of the contract types the team
// can do now (career.json `needs`) at its top two open tiers. SimTest career_test runs it on the real
// numbers and checks the whole fleet is bought within career.json's `limits`, never waiting too long
// for the next thing, and never needing for a contract something not yet on sale.
#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "Contracts/Contracts.h"
#include "Contracts/Economy.h"
#include "VehicleUpgrades.h"

namespace DeadIronVehicleUpgrades
{
struct CareerSpec
{
	double WorkShare = 0.8, TravelHours = 0.25;
	std::map<std::string, std::vector<std::string>> Caps;                       // cap -> upgrades that give it
	std::map<std::string, std::vector<std::vector<std::string>>> Needs;         // contract type -> alternatives
	std::vector<std::string> Fleet;                                             // "kind:ranger", "upg:loadingCrane", "shed:welder", "kit:all"
	std::vector<std::string> Start;                                             // kinds the team has on day one ("scout")
	double MostHours = 0, MostWait = 0;
	// (The Economy setting) the most hours the whole list may take on each level, by its id, for a player
	// who finds and restores; a level not listed uses MostHours.
	std::map<std::string, double> LevelHours;
	// Restoring a truck bought as a wreck: parts at PartsShare of its refurbished price, and HoursBase plus
	// HoursPer1000 for each 1,000 pounds of that price of work in the shed (no contract pay meanwhile).
	double PartsShare = 0.2, HoursBase = 2.0, HoursPer1000 = 0.5;
	bool Load(const Json& J, std::string* Error = nullptr);
};

// What a team has (truck kinds and upgrades bought).
struct Have
{
	std::set<std::string> Kinds, Ups;
	int Trucks = 0;
};

// Whether a team with H can do a contract of type Type (Spec.Needs; a type not listed: any truck).
bool CanDo(const CareerSpec& Spec, const Have& H, const std::string& Type);

struct CareerStep
{
	double Hour = 0;
	std::string What;
	int Price = 0, Purse = 0, TierOpen = 1;
};

struct CareerResult
{
	std::vector<CareerStep> Bought;
	double Hours = 0, LongestWait = 0;
	std::string LongestFor;
	bool bDone = false;
	std::string Stuck;   // why it stopped short ("" when done)
};

// How a scripted player gets its trucks: bought refurbished off the board, bought as a wreck and restored
// in the shed (Spec's restore numbers), or bought as a runner and put right (half the parts and time).
enum class Style { Buy, Restore, Mix };
const char* StyleName(Style S);

// Runs the career. TruckPrice: the board's refurbished price of each kind (Data/Contracts/prices.json).
// Other: the list price of any "shed:<id>" or "kit:<id>" line. Level: the Economy level it plays on
// (its start money, pay, prices and rent); Shares: the order sheet's runner and wreck shares.
CareerResult RunCareer(const CareerSpec& Spec, const Book& Upgrades, const std::vector<DeadIronContracts::TypeDef>& Types,
	const DeadIronContracts::Tuning& Contracts, const std::map<std::string, int>& TruckPrice, double GiveUpHours = 400);
CareerResult RunCareer(const CareerSpec& Spec, const Book& Upgrades, const std::vector<DeadIronContracts::TypeDef>& Types,
	const DeadIronContracts::Tuning& Contracts, const std::map<std::string, int>& TruckPrice, const std::map<std::string, int>& Other,
	const DeadIronContracts::EconomyLevel& Level, Style How, double RunnerShare, double WreckShare, double GiveUpHours = 400);

// The lowest tier at which some way of meeting a contract type's needs is on sale (trucks: tier 1), or
// 0 if none ever is.
int TierToDo(const CareerSpec& Spec, const Book& Upgrades, const std::string& Type);
} // namespace DeadIronVehicleUpgrades

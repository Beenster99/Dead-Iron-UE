// The vehicle upgrades' balance (Docs/VehicleUpgrades.md "Balance and paths", plan stage V6), plain C++.
//
// A scripted career: a team with the free Ranger and an empty purse works the contracts open to it and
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
#include "VehicleUpgrades.h"

namespace DeadIronVehicleUpgrades
{
struct CareerSpec
{
	double WorkShare = 0.8, TravelHours = 0.25;
	std::map<std::string, std::vector<std::string>> Caps;                       // cap -> upgrades that give it
	std::map<std::string, std::vector<std::vector<std::string>>> Needs;         // contract type -> alternatives
	std::vector<std::string> Fleet;                                             // "kind:ranger", "upg:loadingCrane"
	double MostHours = 0, MostWait = 0;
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

// Runs the career. TruckPrice: the noticeboard's price of each kind (Data/Contracts/prices.json); the
// first truck is free.
CareerResult RunCareer(const CareerSpec& Spec, const Book& Upgrades, const std::vector<DeadIronContracts::TypeDef>& Types,
	const DeadIronContracts::Tuning& Contracts, const std::map<std::string, int>& TruckPrice, double GiveUpHours = 400);

// The lowest tier at which some way of meeting a contract type's needs is on sale (trucks: tier 1), or
// 0 if none ever is.
int TierToDo(const CareerSpec& Spec, const Book& Upgrades, const std::string& Type);
} // namespace DeadIronVehicleUpgrades

// The Economy setting (Docs/Contracts.md "The Economy setting"), plain C++: how forgiving the game's money
// is, chosen when a game starts (Settings > Gameplay > Economy, beside the Weather) and kept for that game.
//
// The benchmark (the person approved it, 9 Dec 2026, "Dead Iron UE: game economy analysis"): a pound in the
// game is a pound in 1980 Britain, and an hour of play is about one working day. Every lever of every level
// is one number in Data/Contracts/economy.json, so a level is tuned without touching code. A level changes
// money only, with one exception: the book shows only what you have discovered (`booksNeedDiscovery`; the
// person, 8 Dec 2026, new vehicles plan stage N0b, "it helps to make discovery worth it"). A kind of vehicle
// is in the parts book, its manual on the shelf and its chart on the fault board only once the team owns
// one, has surveyed a wreck of one, or has had one in a shed bay. Docs/Discovery.md.
#pragma once

#include <string>
#include <vector>

#include "Contracts/Contracts.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronContracts
{
struct EconomyLevel
{
	std::string Id, Name, About;
	int StartMoney = 500;
	// The Scout every game starts with: the order sheet's condition (Data/Shop/prices.json vehicles) and
	// what its engine is found in (Sim/Fix/Faults.h: "neglectedSound" none, "neglectedFault" one small
	// fault, "random" one that stops it).
	std::string StartCondition = "rough", StartFix = "neglectedFault";
	double Pay = 1.0;        // times every contract's pay
	double Prices = 1.0;     // times everything the team buys (parts, kit, supplies, trucks, upgrades)
	double Fuel = 1.0;       // times that again for fuel (diesel, petrol)
	double PartSale = 1.0;   // times what Mr Hughes gives for a part (Data/Shop/prices.json trade.sell)
	double TruckSale = 1.0;  // times what a restored truck sells for (the truck sale's own share)
	double Stock = 1.0;      // times how often a reconditioned or used part is in (trade.reconIn, usedIn)
	double LateFloor = 0.5;  // what a job pays at the very end of its lateness
	int Rent = 0;            // the yard's rent, taken every RentHours of play (0: none)
	double RentHours = 7.0;  // a week: seven working days, an hour of play each
	bool bBooksNeedDiscovery = false;
};

struct Economy
{
	std::vector<EconomyLevel> Levels;
	std::string Default = "fair";
	// Basic rescue kit a first job wants (Data/Kit/items.json ids), for the start money's check.
	std::vector<std::string> BasicKit;
	static Economy Read(const DeadIronSim::Json& J);
	// The level of an id, or the default's (or a plain one if the file had none) for an unknown id.
	const EconomyLevel& Find(const std::string& Id) const;
};

// A price on a level: Base times Prices (and Fuel for fuel), to the nearest pound, never under one.
int Dear(int Base, const EconomyLevel& L, bool bFuel = false);
// The contract numbers on a level: its start money, pay, late floor and rent.
Tuning OnLevel(Tuning T, const EconomyLevel& L);
// The Award id a book carries its level in ("economy:<id>"), and the level a book was started on
// ("" if none: a game from before the setting, which plays on the default).
std::string EconomyAward(const std::string& Id);
std::string EconomyOf(const Book& B);
// The Award ids for the start's Scout, and for a kind of truck the team has discovered (surveyed, owned or
// had in a bay), which puts it in the parts book, on the manual shelf and on the fault board.
inline const char* StartTruckId() { return "startScout"; }
std::string SurveyedAward(const std::string& Kind);
} // namespace DeadIronContracts

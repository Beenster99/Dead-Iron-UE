// CLOSING THE GAME LOOP, stage L3: restore or break (Docs/RestoreOrBreak.md). Scarce big parts, plain C++17
// with no Unreal types.
//
// The plan (approved by the person 9 Dec 2026): the shop can't supply everything. Service items and small
// parts stay on the shelf as now. The big, type-specific pieces (engines, gearboxes, axles, cab and body
// panels, glass) are scarce: sometimes in stock at a price, sometimes on a long order, sometimes not to be had
// new at all for the rarer trucks. The person's answer: common trucks mostly available, rare ones often not.
// Nothing is ever impossible, only slower or dearer: a part not in today can always be ordered, and comes
// after its kind's wait.
//
//   - A kind's RARITY (common, uncommon, rare) and whether it is FIND ONLY (never on the order board: its new
//     parts are never in stock, only made to order) come from Data/Vehicles/kinds.json, which the new find
//     vehicles set; a kind it doesn't name falls back to Data/Loop/scarcity.json "kinds".
//   - A part is BIG by its place and its parts-book section (scarcity.json "big").
//   - For a big part, the rarity sets the chance the makers have one today, Mr Hughes's chances, the days an
//     order takes, and a premium over the list price. A small part is as Shop/Trade.h always had it.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronLoop
{
enum class ERarity : unsigned char
{
	Common,
	Uncommon,
	Rare,
	FindOnly,   // never on the order board: found, or made to order
	Count
};
const char* RarityWord(ERarity R);       // "common", "uncommon", "rare", "findOnly"
bool RarityOf(const std::string& Word, ERarity& Out);

struct RarityRule
{
	double NewIn = 0.94;    // the chance the makers have a new one on a day
	double ReconBy = 1.0;   // Mr Hughes's chance of a reconditioned one, times this
	double UsedBy = 1.0;    // and a used one
	int OrderDays = 1;      // shop days an order takes when none is in
	double Premium = 1.0;   // over the list price
	std::string Words = "easy to come by";
};

struct ScarcityTuning
{
	// Big parts.
	std::vector<std::string> BigPlaces = {"engine", "engineDiesel", "cylinderHead", "gearbox", "axle*", "transfer*", "screen*", "tailWindow"};
	std::vector<std::string> BigGroups = {"cab", "doors", "front", "body"};
	double GroupMinKg = 8;
	std::vector<std::string> Never = {"mirror*", "lamp*", "wheel*", "bulb*", "load", "upg_*"};
	RarityRule Rules[int(ERarity::Count)];
	std::map<std::string, ERarity> Kinds;   // a kind's rarity (scarcity.json "kinds", then kinds.json over it)
	std::map<std::string, bool> FindOnly;   // kinds.json's "findOnly"
	ERarity Unknown = ERarity::Rare;

	ScarcityTuning();
	// scarcity.json.
	void Read(const DeadIronSim::Json& J);
	// Data/Vehicles/kinds.json: each kind's "rarity" and "findOnly", where it gives them, over scarcity.json's.
	void ReadKinds(const DeadIronSim::Json& KindsFile);

	// How rare a kind is (a find-only kind is FindOnly whatever its rarity says).
	ERarity RarityOfKind(const std::string& Kind) const;
	// Whether a part is big: its place, its parts-book section (Data/Shop/shop.json group id) and weight.
	bool IsBig(const std::string& Place, const std::string& Group, double Kg) const;
	// The rule a big part of a kind that isn't common goes by; null for the rest (the shop's own rules,
	// Shop/Trade.h, as they always were).
	const RarityRule* ScarceRule(const std::string& Kind, const std::string& Place, const std::string& Group, double Kg) const;
	const RarityRule& Rule(ERarity R) const { return Rules[int(R) < int(ERarity::Count) ? int(R) : 0]; }
};

// The book's line on a part's supply: "Supply: hard to come by (an order takes about 8 days)" ("" for a part
// that isn't big).
std::string SupplyLine(const RarityRule& R, bool bBig);
// "about 3 days" / "a day".
std::string DaysWords(int Days);
} // namespace DeadIronLoop

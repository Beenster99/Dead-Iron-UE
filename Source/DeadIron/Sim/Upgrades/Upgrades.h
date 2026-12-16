// The shed's upgrades (Docs/Upgrades.md): what there is to buy (Data/Upgrades/upgrades.json), which the
// team owns, whether one can be bought now, and what the owned ones give (kit always to hand, work done
// faster near them, a use at them, a light on them). Plain C++17, no Unreal types: the host keeps one
// FOwned per game, saves it, and replicates its ids; every machine reads the catalogue.
//
// The money is the contract core's purse (UDIContractSubsystem::HostCharge): this only says whether the
// team could afford it, given the purse.
#pragma once

#include <set>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronUpgrades
{
// A light on each of an upgrade's props that are model On (Unreal side: a spot or point light).
struct FLight
{
	std::string On;          // the prop's model id (e.g. "mounted_fluorescent_lights")
	double Lumens = 0.0;
	double Cone = 60.0;      // degrees, full; 180 or more: a point light
	double Pitch = -90.0;    // degrees from the prop's level, down negative
	double Offset[3] = {0, 0, 0};   // cm in the prop's own frame (x right, y front, z up)
	double Colour[3] = {1, 1, 1};
	bool bSwitched = true;   // on the shed's light switch
	std::string Switch;      // "yard": on the yard lights' own switch instead (the floodlights)
	bool bFlicker = false;   // a fire's
};

struct FUpgrade
{
	std::string Id, Name, Group, Gives, Stage;
	int Price = 0;                       // on the game's Economy level (FCatalogue::Reprice)
	int ListPrice = 0;                   // as upgrades.json sets it (the Fair level's)
	bool bBuilt = false;                 // on sale now (else listed as coming with its stage)
	bool bStandard = false;              // every shed has it from the start, free (upgrades.json "standard"; the person
	                                     // 2026-12-16: water from the shed's tap, not bought)
	std::vector<std::string> Needs;      // owned first
	std::vector<std::string> Taps;       // kit kinds always to hand by its props (Data/Kit/items.json)
	std::string BoostWhat;               // "jack", "tyrePump"...
	double BoostX = 1.0, BoostReach = 0.0;   // the rate's multiple within BoostReach cm of its props
	bool bBoostAir = false;              // only while the compressor gives it air (Bench/ADIAirCompressor)
	std::string Use;                     // "clock", "forecast", "tyres": what Interact at its props does
	bool bHolds = false;                 // its props are shelves (tagged DIShelf, DIShopShelf): parts and deliveries go on them
	bool bFirm = false;                  // its props are firm ground (tagged DIFirmGround): no ruts, no bog (Map/DIEstate)
	std::string Unlocks;                 // another area's thing it opens up once bought: "pit", "hoist", "rooms"
	// Kit kinds whose to-hand spots move into this one's props once it's bought (the store shed, the person
	// 2026-12-03: "a store shed where items which will be taken into the field are spawned into"): the planks,
	// the shovel, the strap and the rope are laid in there, not by their own upgrades' props.
	std::vector<std::string> Stores;
	// Its kit stands on the floor beside its first prop, not on top of it (the bunds' cans, the person
	// 2026-12-03: "make diesel can sit on floor next to bund rather than hovering in air").
	bool bTapBeside = false;
	bool bHasLight = false;
	FLight Light;
};

// Why one can't be bought (Ok: it can).
enum class EWhy { Ok, Unknown, Owned, NotYet, Needs, Money };

class FCatalogue
{
public:
	// Reads Data/Upgrades/upgrades.json's text; false (and Error) if it doesn't parse or is inconsistent
	// (a duplicate id, a need that isn't an upgrade, a need of a later stage than what needs it, a cycle).
	bool Read(const DeadIronSim::Json& J, std::string* Error = nullptr);
	bool ReadText(const std::string& Text, std::string* Error = nullptr);
	const std::vector<FUpgrade>& All() const { return List; }
	// Every price on an Economy level (Sim/Contracts/Economy.h): list price times Prices, to the pound.
	void Reprice(double Prices);
	const FUpgrade* Find(const std::string& Id) const;
	// The stage's words for the board ("with the CB radio").
	std::string StageWords(const std::string& Stage) const;
	// The groups in the order they first appear.
	std::vector<std::string> Groups() const;

private:
	std::vector<FUpgrade> List;
	std::vector<std::pair<std::string, std::string>> Stages;
};

class FOwned
{
public:
	bool Has(const std::string& Id) const { return Set.count(Id) > 0; }
	const std::set<std::string>& Ids() const { return Set; }
	std::vector<std::string> List() const { return std::vector<std::string>(Set.begin(), Set.end()); }
	// Whether it can be bought now with Purse pounds; Say: the reason in words for the player.
	EWhy CanBuy(const FCatalogue& C, const std::string& Id, int Purse, std::string* Say = nullptr) const;
	// Adds it (bought or granted). False if unknown or already owned; a grant ignores the stage and needs.
	bool Add(const FCatalogue& C, const std::string& Id);
	void Clear() { Set.clear(); }
	// Adds every standard upgrade (FUpgrade::bStandard): a new shed's, and an old save's that lacked them.
	// Returns how many it added.
	int GrantStandard(const FCatalogue& C);
	// The save's bytes: one id a line. Load keeps only ids the catalogue knows (an upgrade taken out of a
	// later build is dropped, not an error) and returns how many it kept. An upgrade that was renamed or
	// replaced loads as what took its place (Renamed()).
	std::string Save() const;
	int Load(const FCatalogue& C, const std::string& Text);
	// The best multiple the owned upgrades give a rate (1 when none boosts it), and the reach (cm) it
	// holds within (the Unreal side checks the distance to that upgrade's props).
	double Boost(const FCatalogue& C, const std::string& What, double* Reach = nullptr, std::string* By = nullptr) const;
	// Every owned upgrade that boosts What, best first: the game takes the first whose props are in its
	// reach, so a far-off impact wrench doesn't take away the tool board's own x2 at the bench.
	struct FBoost
	{
		double X = 1.0, Reach = 0.0;
		std::string By;
		bool bAir = false;   // only with air from the compressor
	};
	std::vector<FBoost> Boosts(const FCatalogue& C, const std::string& What) const;
	// Every kit kind the owned upgrades keep to hand, with the upgrade that keeps it.
	std::vector<std::pair<std::string, std::string>> Taps(const FCatalogue& C) const;
	// Where a kind kept to hand by Upgrade is laid: Upgrade's own spot, or an owned store's (the store shed)
	// that takes that kind.
	std::string TapPlace(const FCatalogue& C, const std::string& Kind, const std::string& Upgrade) const;

private:
	std::set<std::string> Set;
};

// Upgrades a later build replaced, and what an old save's id loads as (the weather glass and wireless became
// the radio, the parts racking the third grade of shelving, 2026-12-07).
const std::vector<std::pair<std::string, std::string>>& Renamed();

// "£1,250".
std::string Money(int Pounds);
} // namespace DeadIronUpgrades

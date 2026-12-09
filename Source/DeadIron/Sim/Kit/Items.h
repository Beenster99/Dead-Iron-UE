// What a player can hold, pack or carry, and the pack's rules: Dead Iron's src/sim/items.ts (sizes
// and weights, categories, packRefusal) and CONFIG.inventory at 64766a9, read from
// Data/Kit/items.json. Plain C++17, no Unreal types. The Unreal side (Source/DeadIron/Kit) keeps
// each player's hands, pack and hot bar on the host and replicates them; see Docs/Kit.md.
//
// Every area that adds a thing adds its row to items.json in its own pull request, and keeps what
// the thing does in its own folder (the row's `owner`).
#pragma once

#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronKit
{
// What a thing is for (Dead Iron's five categories).
enum class ECategory
{
	Tool,      // a hand tool: every player has their own, always to hand (the backpack's own place)
	Supply,    // used up: carried and packed
	Equipment, // heavy and kept: on a truck or the bench, never packed
	Part,      // goes on a truck (the batteries); carried, never packed
	Kit,       // the recovery kit (Recovery's)
};

// Small and medium things go in the pack; large ones only in the hands.
enum class ESize
{
	Small,
	Medium,
	Large,
};

enum class ERefusal
{
	None,  // it goes in
	Tool,  // a tool has its own place in the backpack (always to hand)
	Truck, // equipment and parts live on a truck or the bench
	Large, // too big for the pack: carried in the hands
	Heavy, // the pack is too full for it
};

struct ItemKind
{
	std::string Id, Name, Owner, Actor;
	ECategory Category = ECategory::Supply;
	ESize Size = ESize::Medium;
	double Kg = 1;       // empty
	double Density = 0;  // kg a litre of what it holds
	double Capacity = 0; // litres (or uses) when full; 0 for a thing that holds nothing
	// It comes empty (bought or made: a drain tub, the waste drum), where a can comes full.
	bool bEmpty = false;
	// A tool every player always has (category Tool).
	bool bBackpack = false;
	// What it is made of, lying down as a Chaos body (a Data/Physics/materials.json name, Docs/Physics.md).
	std::string Mat = "steel";
	// A tool that comes with a shed upgrade (its id, Data/Upgrades/upgrades.json): to hand only once it is bought.
	std::string Needs;
};

class ItemTable
{
public:
	bool FromJson(const DeadIronSim::Json& J, std::string* Error = nullptr);
	bool LoadFile(const std::string& Path, std::string* Error = nullptr);

	const ItemKind* Find(const std::string& Id) const;
	const std::vector<ItemKind>& All() const { return Kinds; }
	// What the pack takes (kg).
	double PackKg() const { return PackMax; }
	// The hot bar's ten keys as it starts (1 2 ... 9 0): an id each, "" for nothing (key 1: hands empty).
	const std::vector<std::string>& DefaultHotBar() const { return HotBar; }

	// What a thing weighs now (kg): itself, and a can's contents.
	double MassOf(const ItemKind& K, double Amount) const { return K.Kg + K.Density * (Amount > 0 ? Amount : 0); }
	// Why a thing will not go in a pack already weighing PackNowKg, or None if it will.
	ERefusal PackRefusal(const ItemKind& K, double Amount, double PackNowKg) const;

private:
	std::vector<ItemKind> Kinds;
	std::vector<std::string> HotBar;
	double PackMax = 15;
};

const char* RefusalWords(ERefusal R);
} // namespace DeadIronKit

// The shed's noticeboard, plain C++ (Docs/Shed.md "The noticeboard"): what it offers and where an ordered
// vehicle stands. The Unreal side is Source/DeadIron/Shed (UDIShedSubsystem::HostOrder, the board's panel).
//
// A lonely shed, as in Dead Iron: the players start in it with nothing in the yard, walk up to the
// noticeboard and order the vehicle they start in. The board offers every kind in Data/Vehicles/index.json
// that the truck sim can drive (the trucks first, in the index's order, then the trailers), and the engine
// crane for lifting engines out in the shed.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronShed
{
// One line on the board.
struct Offer
{
	std::string Kind;    // the vehicle kind (Data/Sim/Vehicles/<kind>.json), or "crane"
	std::string Name;    // "Ranger"
	std::string About;   // "ex-army 4x4 cargo truck"
	bool bTrailer = false;
	bool bCrane = false;
};

// The kind the engine crane goes by on the board.
inline const char* CraneKind() { return "crane"; }

// The board's list from Data/Vehicles/index.json ({"kinds": {"<kind>": {"name": "Name: about"}}}).
// Ported(kind) says whether the truck sim drives that kind (the game asks UDITruckSubsystem::SimOf);
// IsTrailer(kind) whether it's a trailer. Trucks first in the index's order with the Ranger (the first
// truck) at the top, then trailers, then the crane.
std::vector<Offer> ReadOffers(const DeadIronSim::Json& Index, const std::function<bool(const std::string&)>& Ported,
	const std::function<bool(const std::string&)>& IsTrailer);

// "Ranger: ex-army 4x4 cargo truck (the first truck)" -> name "Ranger", about "ex-army 4x4 cargo truck";
// a bracketed note at the end is dropped. No colon: all of it is the name.
void SplitName(const std::string& Full, std::string& Name, std::string& About);

// Where an ordered vehicle may stand, in the order to try them: the bay itself, then places side by side
// with it (to its right and left, one painted bay apart: 3 m, Data/Shed/layout.json "bays"), then rows ahead of and behind
// those. In the bay's frame, metres: Ahead along its nose, Right to its right.
struct Spot
{
	double Ahead = 0.0, Right = 0.0;
};
std::vector<Spot> SpotsRound(double Gap = 3.0, double Row = 9.0, int Beside = 3, int Rows = 1);

// How many ordered vehicles may stand about at once (a full yard: the board says so until one goes).
constexpr int MostOrdered = 6;
} // namespace DeadIronShed

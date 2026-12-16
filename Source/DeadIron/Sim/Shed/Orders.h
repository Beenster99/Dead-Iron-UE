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

#include "V3/Pilot.h"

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
	// (V3, Docs/V3.md) A variant's line: Kind is the line's own id ("surveyor3"), Base the kind it stands
	// as ("surveyor": its meshes, sim, prices) and Variant what it carries ("v3"). Empty for every other line.
	std::string Base;
	std::string Variant;
	// The kind the truck that stands in the yard is: Base for a variant's line, else Kind.
	const std::string& Stands() const { return Base.empty() ? Kind : Base; }
};

// The kind the engine crane goes by on the board.
inline const char* CraneKind() { return "crane"; }

// The board's list from Data/Vehicles/index.json ({"kinds": {"<kind>": {"name": "Name: about"}}}).
// Ported(kind) says whether the truck sim drives that kind (the game asks UDITruckSubsystem::SimOf);
// IsTrailer(kind) whether it's a trailer. Trucks first in the index's order with the Ranger (the first
// truck) at the top, then trailers, then the crane. Kinds (Data/Vehicles/kinds.json, may be null): a kind
// it marks findOnly is never offered (new vehicles plan: a find is only ever found, Docs/NewVehicles.md).
std::vector<Offer> ReadOffers(const DeadIronSim::Json& Index, const std::function<bool(const std::string&)>& Ported,
	const std::function<bool(const std::string&)>& IsTrailer, const DeadIronSim::Json* Kinds = nullptr);
// Whether Data/Vehicles/kinds.json marks a kind find-only (never ordered, only found as a wreck).
bool FindOnly(const DeadIronSim::Json* Kinds, const std::string& Kind);

// (V3) Adds a line for each variant (Data/V3/pilot.json, Sim/V3/Pilot) right after its base kind's
// line; a variant whose base kind isn't on the board is left off. A variant marked "only" (it replaced its
// base kind) gets no line of its own: the base kind's line takes its name and carries it.
void AddVariants(std::vector<Offer>& Offers, const std::vector<DeadIronV3::Variant>& Variants);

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

// Where a small machine (the engine crane) may stand: rings round the bay from Near to Far metres, a point
// about every Step metres along each ring, nearest first (0.17.0: the crane's three spots beside the bay
// were all taken by trucks and kit, so an order paid for nothing came). Not on the bay itself.
std::vector<Spot> FloorSpotsNear(double Near = 3.0, double Far = 14.0, double Step = 1.0);

// How many ordered vehicles may stand about at once (a full yard: the board says so until one goes).
constexpr int MostOrdered = 6;
} // namespace DeadIronShed

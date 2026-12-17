// CARRYING PARTS: Dead Iron's load floor (src/sim/cargo.ts at 64766a9), in plain C++17 with no Unreal
// types. Docs/Cargo.md; numbers in Data/Cargo/cargo.json.
//
// A part off a truck put on a load floor (a truck's bed or deck, the box trailer's floor: `loadFloor` in
// her Data/Sim/Vehicles JSON) takes the room its shape takes lying down, and goes only where it fits:
// inside her floor and clear of what is there already. Asked for at a spot, it goes there if it fits,
// else the nearest place that does (turned a quarter if it fits only that way), then slid forward as far
// as it goes and over to the nearer side, so a bed fills from the front. With no clear floor left it is
// STACKED on what is there (a wheel on a wheel), up to `High` m above her floor, mostly over what holds
// it up; curved shells NEST (a wing in a wing). Take one out from under and what was on it comes down
// (Settle). Its weight rides where it lies (Weigh): she sits down at the back with a load there.
//
// Everything here is in her design frame (m): x across (her floor is -X..X), z along her (Z0 front to Z1
// back), y up. A part is reduced to its box lying down: half its size across and along at yaw 0, and
// its height. The Unreal side (Source/DeadIron/Cargo) works the boxes out from the parts' meshes.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace DeadIronCargo
{
struct Tuning
{
	double Overhang = 0.06;   // a part may hang this far over the floor's edge (m)
	double Tail = 0.6;        // and this far over her tail (a long thing over the tailgate)
	double Gap = 0.01;        // parts lie this far apart at least
	double Step = 0.08;       // a place is looked for in steps of this (m)
	double TurnCost = 0.3;    // turning it a quarter to fit counts as this much further off
	double High = 1.2;        // a stack's top no higher than this above her floor
	double Held = 0.5;        // a stacked part has this much of its footprint over what holds it up
	double Even = 0.08;       // things within this of the highest count as holding it
	double LiftCost = 1.5;    // each metre up counts as this much further off
	double SquareCost = 2;    // each tenth not over what holds it up counts a tenth of this
	double Nest = 0.3;        // a shell nested on one of its family adds this much of its height
	double Edge = 0.06;       // overlapping another by no more than this is beside it, not on it
	std::vector<std::string> Nests{"wing", "bonnet", "door"};

	bool LoadFile(const std::string& Path, std::string* Error = nullptr);
};

// Her load floor (design frame, m). Top: the roof inside over it (0: open, a bed).
struct Floor
{
	double X = 0, Z0 = 0, Z1 = 0, Y = 0, Top = 0;
	// (Vehicle upgrades, V5) How high a stack may stand on this floor, if not the Tuning's (0): a tilt or a
	// body over her bed holds a load in higher (her tuning's loadFloor.high, set by the upgrade).
	double High = 0;
};

// A rectangle on her floor: x across, z along.
struct Room
{
	double X0 = 0, X1 = 0, Z0 = 0, Z1 = 0;
};

// A part's box lying down: half its size across (HX) and along (HZ) at yaw 0, and how tall it stands (m).
// Nest: the family a curved shell nests with (NestOf), empty for the rest.
struct Shape
{
	double HX = 0, HZ = 0, H = 0;
	std::string Nest;
};

// A part on her floor: its middle at (X, Z), turned Yaw (radians, about her up), resting Lift m above
// her floor.
struct Laid
{
	std::string Id;
	Shape S;
	double X = 0, Z = 0, Yaw = 0, Lift = 0;
	double Mass = 0;
};

// Where a part goes.
struct Spot
{
	double X = 0, Z = 0, Yaw = 0, Lift = 0;
};

// The family a part nests with: its place's name less a side's L or R (wingL and wingR nest) for the
// places in Tu.Nests, with its kind; empty for the rest (a wheel does not nest).
std::string NestOf(const std::string& Kind, const std::string& Place, const Tuning& Tu);

// The room a part takes lying at (X, Z) turned Yaw.
Room Footprint(const Shape& S, double X, double Z, double Yaw);

// Where a part may go on her floor, asked for at (X, Z) turned Yaw (see the header). Fixed: the rooms
// nothing is stacked on (her own load, her tool chest, the kit on a trailer's floor); On: the parts
// on her floor already. Slide false: where it was asked for if it fits there (not slid forward).
// Nothing if there is no room for it on her (too big for her floor, too tall under her roof, or full).
std::optional<Spot> RoomFor(const Floor& F, const std::vector<Room>& Fixed, const std::vector<Laid>& On, const Shape& S, double X, double Z, double Yaw,
							const Tuning& Tu, bool bSlide = true);

// What is on her floor rests on what is under it: lowest first, each down to the top of what it is
// over (a part taken from under another lets it down). Changes the Lifts; true if any changed.
bool Settle(std::vector<Laid>& On, const Tuning& Tu);

// Their weight (kg) and where it rides (design frame, a little above where each lies).
struct Weight
{
	double Kg = 0;
	double X = 0, Y = 0, Z = 0;
};
Weight Weigh(const Floor& F, const std::vector<Laid>& On);

// Where a ratchet strap over a load is hooked (any one frame and unit, x across her, y up): on the surface the load
// stands on, either side of it across her, a hand's width (Reach) out from it, never past that surface's edges
// (unless the load itself hangs over one: then just beyond the load's edge), at that surface's height. A load on her
// floor is lashed to her floor; one on her roof or roof rack to the roof's edges, where its bars are. Never up a side,
// on a seat or on her roof over a floor load (0.19.0 playtest, the person: "you dont strap things to the ceiling, you
// strap them to the floor!" and "sometimes we may lash things to the roof bars ... the selection for where to lash to
// needs to be smarter"). Surface null: on whatever the load stands on (LoadBottom), a hand's width out.
constexpr double StrapReach = 0.15;   // m
struct StrapSurface
{
	double Lo = 0, Hi = 0;   // its edges across her
	double Top = 0;          // its height
};
struct StrapEnds
{
	double X0 = 0, X1 = 0;   // across her, the near (lower x) end and the far one
	double Y = 0;            // their height: the surface's top
};
// (Inset: hooks kept this far in from the surface's edges; Over: beyond a load's edge where it hangs over one.)
StrapEnds StrapAnchors(const StrapSurface* S, double LoadX0, double LoadX1, double LoadBottom, double Reach = StrapReach, double Inset = 0.02,
					   double Over = 0.03);
} // namespace DeadIronCargo

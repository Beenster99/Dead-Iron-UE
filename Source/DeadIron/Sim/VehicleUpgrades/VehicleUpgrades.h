// Vehicle upgrades, plain C++17 with no Unreal types (Docs/VehicleUpgrades.md, plan stage V0).
//
// An upgrade is a real part that bolts to one of a vehicle's fitting points and changes that truck's
// own tuning while it is on her. Any truck takes any upgrade her points allow (trucks cross roles);
// the limit is the weight her engine can carry, not how many. Upgrades wear: a bent or holed one does
// less, until it is repaired with the tools that straighten and fill any part.
//
//  - Fitting points: Data/Vehicles/<kind>/points.json (written by Tools/vehicle_upgrades/upgrades.py):
//    named places with a size and a strength, and her allowance (kg of upgrades).
//  - The upgrades: Data/VehicleUpgrades/upgrades.json. Each goes into every vehicle.json whose points
//    take it as an add-on place "upg_<id>" (Sim/Workshop's register: bolts, mass, paint, `on`), so
//    taking it off, carrying it and putting it on is the workshop's own work. Fits() here is the same
//    rule the tool writes by (SimTest checks they agree), for saying why one does not go on.
//  - Its effect: Edits on the kind's tuning JSON (Data/Sim/Vehicles/<kind>.json), made on a copy for
//    one truck (ApplyEdits), from which a VehicleSpec and a TruckSim for her alone are built.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronVehicleUpgrades
{
using DeadIronSim::Json;
using DeadIronSim::V3;

// A place on a vehicle an upgrade bolts to (vehicle.json's frame: glTF, m, y up, x her left, z forward).
struct Point
{
	std::string Id;          // "roof", "axle1"
	std::string Type;        // front, roof, cab, bed, rear, bay, under, axle, pto
	std::string Label;       // "rear axle"
	V3 At;
	double Size[3] = {0, 0, 0};   // the box (m) what bolts here must fit in: across, up, along
	double StrengthKg = 0;        // kg it carries
};

struct Points
{
	std::string Kind;
	double AllowanceKg = 0;       // kg of upgrades she can carry
	std::vector<Point> List;
	// (V4) Upgrades her point would take but that have no room on her: every way the tool tried to sit
	// one there cut into something of hers (Tools/vehicle_upgrades/clearance.py).
	std::vector<std::string> NoRoom;
	bool Load(const Json& J, std::string* Error = nullptr);
	bool LoadFile(const std::string& Path, std::string* Error = nullptr);
	const Point* Find(const std::string& Id) const;
	std::vector<const Point*> OfType(const std::string& Type) const;
};

// A change to a tuning number while the upgrade is on her: "suspension.rear.stiffness" times 1.35.
struct Edit
{
	enum class EOp : uint8_t { Add, Mul, Set };
	std::string Path;
	EOp Op = EOp::Mul;
	double Value = 1;
};

// (V4) A lamp an upgrade carries: where on it (vehicle.json's frame, m from the upgrade's own pivot),
// which way (Yaw degrees round from her nose: 0 ahead, 180 behind; Dip degrees down), how bright
// (lumens), how far its light reaches (m, where it is cut), its cone (inner and outer, degrees from its
// middle), and the switch it is on: "lights" (her lamps switch) or "work" (her work lamps switch).
struct Beam
{
	std::string Switch = "lights";
	V3 At;
	double Yaw = 0, Dip = 0, Lumens = 0, Reach = 0, Inner = 0, Outer = 0;
};

// (V4) A control an upgrade adds to her cab, clicked where it is (vehicle.json's frame, m from the
// upgrade's own pivot): its id is one the cab already works ("ctis", "workLights").
struct UpgradeControl
{
	std::string Id, Label;
	V3 At;
	double Reach = 0.06;
};

struct Upgrade
{
	std::string Id, Label, Family, About;
	std::string Point;            // the type of point it bolts to
	std::string Axle;             // an axle upgrade: "rear" (her last axle), "front" (her first), "" any
	std::string Needs;            // "engine": only on a vehicle with one
	double Size[3] = {0, 0, 0};
	double Mass = 0;
	int Price = 0;
	std::vector<Edit> Edits;
	std::vector<std::string> Home;   // the kinds it is only for (a truck's home upgrades); empty: any
	// (V4) The kinds it is not for, and why ("she has her own from the factory").
	std::vector<std::string> NotOn;
	std::string NotOnWhy;
	// (V4) Another upgrade it works through (air horns and the tyre pressure kit need the compressor's
	// air). It bolts on without it, and does nothing until that is on her too.
	std::string Requires;
	// (V4) Where on its point it sits (m from the point, vehicle.json's frame), so several share one.
	V3 Offset;
	std::vector<Beam> Beams;
	std::vector<UpgradeControl> Controls;
	std::string PlaceId() const { return "upg_" + Id; }
};

struct Family
{
	std::string Id, Name, Stage;
};

struct Tuning
{
	double KgPerKw = 6;           // her allowance: this many kg for each kW of her engine's best
	double TrailerShare = 0.25;   // a vehicle with no engine: this share of her own mass
	double ArrivalChance = 0.2;   // a truck that is not new arrives with an old upgrade on her (< 1 in 4)
	double ArrivalFromAge = 0.3;  // .. from this age
	double WearFrom = 0.15;       // wear below this does nothing
	double WearStep = 0.05;       // effects move in these steps (a truck's tuning is rebuilt only then)
};

class Book
{
public:
	Tuning Tune;
	std::vector<Family> Families;
	std::vector<Upgrade> List;
	bool Load(const Json& J, std::string* Error = nullptr);
	bool LoadFile(const std::string& Path, std::string* Error = nullptr);
	const Upgrade* Find(const std::string& Id) const;
	// The upgrade whose place this is ("upg_helperSprings"), or null for any other part.
	const Upgrade* OfPlace(const std::string& PlaceId) const;
	const Family* FamilyOf(const Upgrade& U) const;
};

// Where an upgrade bolts on a kind, or why it doesn't go on her at all (for the hands' and the book's
// words: "too heavy for her roof (120 kg; it takes 80 kg)").
struct FitResult
{
	const Point* At = nullptr;
	std::string Why;
	explicit operator bool() const { return At != nullptr; }
};
FitResult Fits(const Upgrade& U, const std::string& Kind, const Points& P, bool bHasEngine);
// Where an upgrade's own pivot is on her when it bolts to At (vehicle.json's frame): the point and its offset.
V3 PlaceAt(const Upgrade& U, const Point& At);
// vehicle.json's frame (glTF: x her left, z forward) to her design frame (x right, -z forward), and back.
inline V3 DesignOf(const V3& Gltf) { return V3(-Gltf.x, Gltf.y, -Gltf.z); }

// Her engine's best power (kW) from her tuning's torque curve up to her governed speed; 0 if none.
double PeakKw(const Json& Sim);
// kg of upgrades she can carry: Tune.KgPerKw of her best kW; a trailer (or a kind with no tuning: Sim
// null) Tune.TrailerShare of her Mass.
double Allowance(const Tuning& Tune, const Json* Sim, double Mass);

// What an upgrade may not change: what she is built as (her mass and its centre, her axles, wheels,
// tracks, trailer coupling). The drawn truck is placed by her centre of mass: a change there would
// leave her model adrift of her sim. (An upgrade's own weight is her parts' mass, the workshop's.)
bool Forbidden(const std::string& Path);
// Applies U's edits to Tuning (a copy of her kind's JSON) at Scale (1 new, 0 worn out: an Add adds
// Value*Scale, a Mul multiplies by 1 + (Value-1)*Scale, a Set takes Value once Scale >= 0.5). An Add or
// a Set makes a number her tuning hasn't got (from 0), and the blocks on its way ("ctis" on a truck
// with none, so she has the tyre pressure system the kit brings). False, and Error says why, if a Mul's
// path is not a number in the tuning, or a path is Forbidden or runs through something not a block.
bool ApplyEdits(Json& Tuning, const Upgrade& U, double Scale, std::string* Error = nullptr);

// How worn an upgrade is from its part's condition (Sim/Workshop PartFinish: holes 0..1, bend 0..1),
// and the share of its effect it still gives, in Tune.WearStep steps.
double Wear(double Holes, double Bend);
double EffectOf(const Tuning& Tune, double Wear);

// The upgrade a truck arrives with: Tune.ArrivalChance of trucks at least Tune.ArrivalFromAge old get
// one of the upgrades her kind takes (OnHer: the upgrade ids her register has places for), picked by
// Seed. "" for none. The same Seed always gives the same answer.
std::string Arrival(const Book& B, const std::vector<std::string>& OnHer, double Age, uint32_t Seed);

// What is on a truck, for knowing when her tuning must be made again: (id, effect) pairs, sorted.
using Fitted = std::vector<std::pair<std::string, double>>;
std::string Signature(Fitted F);
// (V4) What works of what is on her: an upgrade that Requires another does nothing (effect 0) unless
// that one is on her and working too.
Fitted Working(const Book& B, Fitted F);
// (V4) What a missing upgrade's lack says: "needs an onboard compressor on her to work", or "".
std::string Lacks(const Book& B, const Upgrade& U, const Fitted& F);
} // namespace DeadIronVehicleUpgrades

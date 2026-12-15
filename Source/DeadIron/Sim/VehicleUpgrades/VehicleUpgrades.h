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

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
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
	std::string Path;             // dotted; a list's element by number or "last" ("gearbox.gears.last")
	EOp Op = EOp::Mul;            // (Set also sets a true/false switch: 1 true)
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

// (V5) A crane or boom an upgrade is (TruckCrane.h): its pin's height over its base, the hook's reach
// out from her slewing pivot (m), its stages, how far it turns either way from straight back (degrees),
// what it lifts (kg x m of reach, and never more than MaxKg), the share of that with no legs down, and
// whether it slings a truck by her bumper or frame.
struct CraneSpec
{
	double Post = 0, ReachMin = 0, ReachMax = 0;
	int Stages = 1;
	double Slew = 0, MomentKgm = 0, MaxKg = 0, NoLegs = 1;
	bool Rigs = false;
};

// (V5) Stabiliser legs: the share of a crane's rating with them down, how far out they run (m) and how
// far down their jacks reach.
struct LegsSpec
{
	double Share = 0, Out = 0, Drop = 0;
};

// (V4) A gauge an upgrade carries ("tilt", "oilTemp", "wade"): its face's middle on the part (vehicle.json's
// frame, m from the upgrade's own pivot; the tool writes it on her) and its face's radius. Its face looks
// back at her driver (Sim/Dash GaugeSpot).
struct UpgradeGauge
{
	std::string Dial;
	V3 At;
	double Radius = 0.022;
};

struct Upgrade
{
	std::string Id, Label, Family, About;
	std::string Point;            // the type of point it bolts to
	std::string Axle;             // an axle or wheel upgrade: "front" (her first), "rear" (her last), "rears" (all but her
	                              // first), "all" (every one, its weight shared), "" (her first)
	std::string Needs;            // "engine": only on a vehicle with one
	std::string Slot;             // one upgrade of a slot on her at a time ("winchDrum"); "" none
	double Size[3] = {0, 0, 0};
	// Where in its point's box it sits (m: across, up, along, from the point's middle). Upgrades at the
	// same point keep to their own boxes (SimTest and the tool refuse two that overlap), so any number
	// of them can be on her with nothing drawing through anything else.
	double Offset[3] = {0, 0, 0};
	double Mass = 0;
	// (V5) Ballast: its weight is its work (ballast blocks), and doesn't count against her allowance.
	bool Ballast = false;
	int Price = 0;
	// (V6) The contract tier (1..5, Sim/Contracts) from which the parts book sells it: the bigger kits
	// come on sale as the team's work gets heavier.
	int Tier = 1;
	std::vector<Edit> Edits;
	std::vector<std::string> Home;   // the kinds it is only for (a truck's home upgrades); empty: any
	// The kinds that come with it on (its place is on her as she comes, not an add-on: the Carrier's lashing
	// points, 15 Dec 2026). The parts book still sells it there, to replace a worn or missing one.
	std::vector<std::string> Standard;
	bool StandardOn(const std::string& Kind) const { return std::find(Standard.begin(), Standard.end(), Kind) != Standard.end(); }
	// (V4) The kinds it is not for, and why ("she has her own from the factory").
	std::vector<std::string> NotOn;
	std::string NotOnWhy;
	// (V4) Another upgrade it works through (air horns and the tyre pressure kit need the compressor's
	// air). It bolts on without it, and does nothing until that is on her too.
	std::string Requires;
	std::vector<Beam> Beams;
	std::vector<UpgradeControl> Controls;
	std::vector<UpgradeGauge> Gauges;
	// Recovery gear (V3, RecoveryGear.h): a guard takes the knocks in its zone ("front", "under",
	// "sills") instead of her panels, GuardShare of each; kit her mounts carry over her kind's loadout.
	std::string GuardZone;
	double GuardShare = 0;
	std::map<std::string, int> Kit;
	// (V5) Role kits: a crane or boom, legs, or a counterweight (its crane's rating times CraneMoment).
	bool bCrane = false, bLegs = false;
	CraneSpec Crane;
	LegsSpec Legs;
	double CraneMoment = 0;
	// (V5) A field press it carries (the box trailer's workshop fit-out: the game stands a press there, the
	// place's "press" in her vehicle.json), and the rooms it takes on her load floor (her design frame, m:
	// x0, x1, z0, z1), which her cargo keeps clear of.
	bool Press = false;
	// (V5) Its lane is only a band this wide (m) round the rim of its box, across and along: a ring (the
	// spotlight ring round a roof), clear of what stands inside it. 0: all of its box.
	double Rim = 0;
	// Its pieces' boxes, when it stands apart in pieces (two beacons on a roof's back corners: its row's
	// "boxes", each an offset and size): only these take room. Empty: its one box.
	struct Box { double Offset[3] = {0, 0, 0}; double Size[3] = {0, 0, 0}; };
	std::vector<Box> Boxes;
	// (V5) It carries a generator for the work lights (the fit-out's: the tool writes where it stands into
	// her vehicle.json place, "generator"), and what Interact at it does ("morning": the tea stove's wait
	// for first light, as the shed's stove; "" nothing).
	bool Generator = false;
	std::string Use;
	std::vector<std::array<double, 4>> Takes;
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
// Sim: her kind's tuning, when known: one whose edits only set what she has already is refused ("she
// has that already"). The tool writes places by the same rule.
FitResult Fits(const Upgrade& U, const std::string& Kind, const Points& P, bool bHasEngine, const Json* Sim = nullptr);
// Two upgrades whose boxes (Size about Offset) at the same point overlap: they would draw through each
// other on a truck with both on. (Two of one Slot never are both on: never an overlap. A wheel's ride
// the tyre itself, one of each slot: never an overlap.)
bool Overlap(const Upgrade& A, const Upgrade& B);
// vehicle.json's frame (glTF: x her left, z forward) to her design frame (x right, -z forward).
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

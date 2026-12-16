// The recovery kit's numbers, plain C++ (no Unreal types): each kind's winch and tow points (from her
// own Data/Sim/Vehicles/<kind>.json, Dead Iron CONFIG.truck.winch and towPoints), and the kit's
// (Data/Sim/Recovery/kit.json, Dead Iron CONFIG.kit: planks, the strap and block, the kinetic rope,
// the shovel, what each kind carries, how high a post's or a tree's hook sits). Names are Dead Iron's:
// look a number up in its config.ts for what it means.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
struct Json;

// Her winch (Dead Iron CONFIG.truck.winch), in her design frame (x right, y up from the ground, -z forward).
struct WinchSpec
{
	bool Has = false;      // a kind with no winch (the tank) has no hook
	V3 Fairlead;           // where the cable leaves her bumper
	V3 HookRest;           // where the hook hangs at home
	double MaxCable = 45, MinCable = 0.8; // m
	double Speed = 0.22;   // m/s of line at SpeedRpm
	double SpeedRpm = 1000;
	double Pull = 80000;   // N: the safety clutch slips over this
	double Stiffness = 500000, Damping = 60000; // the cable as a spring that only pulls (N/m, N s/m)
	double HookReach = 0.9; // m: how near a hand puts it on
	double Efficiency = 0.6; // the drum's gearing: what reaches the line of what it takes off the crank
	// Not Dead Iron's (vehicle upgrades, Docs/VehicleUpgrades.md "Recovery gear"): an electric winch
	// ("electric": 1) winds at ElectricSpeed whatever her engine is doing, even stopped, and takes
	// nothing off her crank; it draws her battery instead, Drain of its charge a second at full pull (a
	// quarter of that light), and slows as the battery goes flat. Her own winch is engine-driven (0).
	bool Electric = false;
	double ElectricSpeed = 0.16; // m/s
	double Drain = 0.0025;
	// (V5, the Cromarty Sixty: Docs/Haul.md "The low trailer") A trailer has no engine of her own. Dead
	// Iron's Sixty winds her deck winch off the truck that tows her (`"drive": "tug"`: Speed at her tug's
	// revs, nothing uncoupled or with the tug's engine stopped); the loading winch upgrade gives her a
	// small engine of her own on the winch (`"pony"`: PonySpeed m/s whatever is towing her, or nothing).
	bool Tug = false;
	double PonySpeed = 0; // m/s (0: none)
	// (The Carradale car transporter: Docs/CarTrailer.md) A hand winch on her winch post (`"hand"`: HandSpeed m/s
	// of line): no engine anywhere, it winds only while someone stands at its handle working it
	// (RecoveryWorld::SetHand, set each tick by the game from who is at her winch box).
	double HandSpeed = 0; // m/s (0: not a hand winch)
	bool Hand() const { return HandSpeed > 0; }
};

struct TowPointSpec
{
	std::string Name; // Dead Iron's: front, frontLeft, rear, left, right, roofLeft, roofRight
	V3 At;            // design frame
};

// What a kind brings to recovery: her winch and her tow points. (A truck with vehicle upgrades on has
// her own, made from her own tuning: Docs/VehicleUpgrades.md.)
struct RecoverySpec
{
	std::string Kind;
	WinchSpec Winch;
	std::vector<TowPointSpec> TowPoints;
	// (V5, the rear winch upgrade: Docs/VehicleUpgrades.md "The rear winch") A second winch at her tail with
	// its own cable and hook, wound off her engine as her own is. Not Dead Iron's: her tuning's `rearWinch`
	// block (`on` 0 on every kind with an engine until the upgrade sets it 1), its fairlead and hook rest in
	// her design frame (+z her tail), and its pull, speed and cable. The rest of it is a plain drum's.
	bool HasRear = false;
	WinchSpec RearWinch;
	// (0.8.0, the person: "there is no towing winch hook on this truck") The Carrier's and the Surveyor's own
	// winch works her deck or her jib at the back, but her bumper has a winch drum like every other truck's:
	// that one is her second winch, always on (`rearWinch.front` 1, its fairlead and hook rest at her nose),
	// so the rear winch upgrade isn't for her.
	bool SecondAtFront = false;
	// Kit she carries over her kind's loadout (vehicle upgrades: plank mounts), by Dead Iron's kit names.
	std::map<std::string, int> ExtraKit;
	int Point(const std::string& Name) const; // index, or -1
	// From a kind's vehicle JSON (the same file the truck sim loads).
	bool FromJson(const Json& J, std::string* Error = nullptr);
	static bool LoadFile(const std::string& Path, RecoverySpec& Out, std::string* Error = nullptr);
};

struct KitTuning
{
	struct Plank
	{
		double Mass = 22, Length = 2.4, Width = 0.32, Thick = 0.06, Mu = 0.62, Soft = 0.02;
		double Spread = 0.2, Creep = 0.012, MaxSink = 0.3, GroundLoad = 70000, BridgeLoad = 26000, Gap = 0.05;
		double CrackRate = 2.5, FatigueFrom = 0.7, Fatigue = 0.03;
	} Plank;
	struct Strap
	{
		double Mass = 12, Rating = 170000, Worn = 0.5, FatigueFrom = 0.8, Fray = 0.05, ReeveReach = 1.2, RigReach = 1.0;
	} Strap;
	struct Rope
	{
		double Mass = 9, Length = 9, Stiffness = 28000, Damping = 5000, Strength = 75000, Worn = 0.5, FrayFrom = 0.6, Fray = 0.25, HookReach = 0.6;
	} Rope;
	struct Shovel
	{
		double Mass = 3, Depth = 0.08, Radius = 0.38, Stroke = 0.6, DigReach = 2.9, ThrowReach = 4.5;
	} Shovel;
	// The hand winch (Dead Iron CONFIG.kit.puller, sim/handWinch.ts): a lever-worked wire-rope puller every
	// player carries (a tool of their own, not a truck's kit). Its body slung round a tree or post by its own short
	// sling, its wire's hook on a truck's tow point. Each swing of the lever draws in (or lets out) Stroke m; a swing
	// that would make the wire pull past Shear N breaks its shear pin (a little over its Rated 3.2 t). One swing at
	// most every StrokeTime s. Cable m of wire; the hook comes no nearer the body than MinCable. The wire is a spring
	// that only pulls (Stiffness N/m, Damping N s/m) and parts over Strength N.
	struct Puller
	{
		double Mass = 27, Rated = 32000, Shear = 40000, Stroke = 0.04, StrokeTime = 0.35, Cable = 20, MinCable = 0.8;
		double Stiffness = 90000, Damping = 9000, Strength = 100000, DeskStroke = 0.55;
	} Puller;
	// How many of each piece a kind carries (Dead Iron CONFIG.kit.loadout.<kind>.kit, else perTruck).
	std::map<std::string, int> PerTruck;
	std::map<std::string, std::map<std::string, int>> Loadout;
	const std::map<std::string, int>& KitOf(const std::string& Kind) const;
	// The pieces the game never lays on a truck at the start (kit.json "notGiven"; the person, 2026-12-01:
	// "remove the invisible planks and kinetic ropes from all vehicles - these can be added by the player and
	// not provided as default"). Dropped only when DropNotGiven is set (the game sets it; the checks against
	// Dead Iron's traces keep Dead Iron's own loadout).
	std::vector<std::string> NotGiven;
	bool DropNotGiven = false;
	bool Given(const std::string& Piece) const;
	// Pieces every truck carries free in the game (kit.json "everyTruck"; the person, 2026-12-16: the tree strap
	// and the kinetic rope always to hand, "too much friction to keep buying them"): at least this many, over
	// her kind's loadout and NotGiven. Only with DropNotGiven (the traces keep Dead Iron's own loadout).
	std::map<std::string, int> EveryTruck;
	// How many of Piece a truck of Kind starts with: her kind's loadout unless NotGiven, and never fewer than
	// EveryTruck's.
	int StartWith(const std::string& Kind, const std::string& Piece) const;
	// How high a hook sits on a post or a tree above the ground at its foot (Dead Iron ANCHOR_HEIGHT).
	double PostHeight = 0.75, TreeHeight = 0.6;
	double StaticSink = 0.15; // the mud's settling (CONFIG.truck.mud.staticSink): a plank settles as a spread tyre would

	bool FromJson(const Json& J, std::string* Error = nullptr);
	static bool LoadFile(const std::string& Path, KitTuning& Out, std::string* Error = nullptr);
};
} // namespace DeadIronSim

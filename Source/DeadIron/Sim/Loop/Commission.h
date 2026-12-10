// CLOSING THE GAME LOOP, stage L2: commissions (Docs/Loop.md "Stage L2"), plain C++17 with no Unreal types.
//
// The plan (approved by the person 9 Dec 2026, Claude Doc "Dead Iron UE: closing the game loop plan"): a
// customer wants a particular kind of truck, in a particular state, for a reason. It gives restoration a
// brief to meet and the wreck hunt a target.
//
//   - A BRIEF made of things the game can check: the kind, a few must-haves (runs, drives, sound brakes, a
//     named capability fitted, a colour, no rust holes, nothing missing, a tidy body, restored by the team)
//     and one or two extras that raise the price. Each is read off what the customer sees when they look the
//     truck over (TruckLook: the game fills it in from the truck's faults, its parts' paint and rust, its
//     capability list (Capability.h) and its history (History.h)).
//   - THREE KINDS OF CUSTOMER (Data/Loop/commissions.json): working buyers want it reliable and equipped and
//     don't care about paint; collectors want it correct, restored and original and pay most; trade buyers
//     want it cheap, quick and running.
//   - HANDOVER: sometimes the team delivers it to the customer's place on the estate, sometimes the customer
//     comes to the yard with their own vehicle and trailer and the team loads it on and straps it down (the
//     person's answer, 9 Dec 2026). The game does the world's side (Loop/UDICommissionSubsystem).
//   - FORGIVING: dates are rough and generous; running late lowers the price a little at a time and never
//     fails it (the contract is never lost, Contracts' Offer::bNeverLost); a short brief is told exactly
//     what is wrong and can be put right and brought back.
//   - LEADS: a taken commission for a kind the team hasn't got makes the director's rumoured wrecks lean
//     toward that kind (Wanted, Director::SetLeads).
//
// SimTest/Commission checks the rules on the real data.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "Loop/Capability.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronLoop
{
enum class ECustomer : uint8_t
{
	Working,
	Collector,
	Trade,
	Count
};
const char* CustomerWord(ECustomer C);   // "working", "collector", "trade"
bool CustomerOf(const std::string& Word, ECustomer& Out);

enum class EHandover : uint8_t
{
	Deliver,   // the team takes it to the customer's place
	Collect,   // the customer comes to the yard with their own vehicle and trailer
};

// One thing a brief asks. Id: yours (the team has done it up: not bought refurbished off the board, and its
// hand in at least YoursLeast of it), runs, drives, brakes, can (Arg a Need: "winch", "snow:2"), colour (Arg a
// colour's name in commissions.json "colours"), sound (no rust holes), complete (nothing missing), body (Arg
// a word: sound, tidy, fair), restored (the team's hand in enough of it), original (no modern kit), clean.
struct BriefItem
{
	std::string Id, Arg;
	bool bMust = true;
	bool operator==(const BriefItem& O) const { return Id == O.Id && Arg == O.Arg && bMust == O.bMust; }
	// What a brief line says: "Runs and starts", "A working winch", "Painted olive all over".
	std::string Words() const;
};
// Every id an item may have.
const std::vector<std::string>& ItemIds();

// What the customer sees of a truck when they look it over (the game fills it in).
struct LookedPart
{
	std::string Id, Label;
	bool bPaintable = false;
	bool bRepainted = false;   // sprayed since it came (its colour is then Colour)
	int Colour = -1;           // the palette's index (Sim/Workshop/Finish.h), -1 as it came
	double Holes = 0;          // rust-through left open (after filler and plates)
	double Grime = 0;
};
struct TruckLook
{
	std::string Kind;
	bool bDealer = false;                     // bought refurbished off the board (History: bought, "new")
	bool bRuns = false;                       // running now, or ran under its own power lately
	std::vector<std::string> FaultSystems;    // each fault on it now: its system's word (FaultSystemWord)
	int WheelsOff = 0;                        // wheels not on it
	int Missing = 0;                          // counted parts not on it
	double BodyScore = 0;                     // Shop/TruckSale BodyScore: 0 sound .. 1 past saving
	std::vector<LookedPart> Parts;            // its counted parts on it now
	Capabilities Can;
	double Restored = 0;                      // History Counts::Restored
	std::vector<std::string> Upgrades;        // its upgrades on it (ids)
};
// A fault system as TruckLook spells it: "electrical", "ignition", "fuel", "lubrication", "cooling",
// "engine", "drivetrain", "brakes", "steering", "tyres" (Sim/Fix ESystem's order).
const char* FaultSystemWord(int System);

// The numbers (Data/Loop/commissions.json).
struct CommissionTuning
{
	struct Person
	{
		std::string Name, What, At;
	};
	struct Customer
	{
		double Share = 1;          // of the kind's list price
		double LateFloor = 0.75;
		double Hours[2] = {8, 16};
		double Collect = 0.5;      // the chance a commission is collected (for a kind that can be)
		std::vector<std::string> Kinds;
		std::vector<Person> People;
		std::vector<std::string> Reasons;
		std::vector<BriefItem> Must, MustOneOf, Extras;
		int ExtrasCount[2] = {1, 2};
	};
	Customer Customers[int(ECustomer::Count)];
	// Dealing.
	double First = 1200, Every = 2700;
	int Open = 2;
	double BoardMinutes = 300;
	// Checking.
	double ColourShare = 0.8, HoleMost = 0.02, CleanMost = 0.15, RanWithin = 900, YoursLeast = 0.1, RestoredLeast = 0.5, ExtraShare = 0.12;
	std::map<std::string, double> BodyCuts;
	std::map<std::string, int> Colours;
	std::vector<std::string> Modern;
	std::map<std::string, int> Tiers;
	std::map<std::string, std::string> Collect;   // kind -> rig ("cartrailer", "carrier")
	struct Rig
	{
		std::string Tow, Trailer;
	};
	std::map<std::string, Rig> Rigs;
	// Leads: the kinds a wreck may be dealt as for a commission, how often, and how much likelier wrecks are.
	std::vector<std::string> LeadKinds;
	double LeadChance = 0.6, LeadWeight = 2.0;

	bool Load(const DeadIronSim::Json& J);
	const Customer& Of(ECustomer C) const { return Customers[size_t(C) < size_t(ECustomer::Count) ? size_t(C) : 0]; }
};

// A brief's line checked against a truck.
struct CheckLine
{
	BriefItem Item;
	bool bMet = false;
	std::string Why;   // when not met: what is wrong, as the customer says it ("it won't start")
};
std::vector<CheckLine> Check(const std::vector<BriefItem>& Items, const TruckLook& L, const CommissionTuning& T);
bool MustsMet(const std::vector<CheckLine>& Lines);
int ExtrasMet(const std::vector<CheckLine>& Lines);
// What the customer says is wrong, the must-haves only: "It won't start, and the brakes need seeing to."
// "" when every must-have is met.
std::string Shortfall(const std::vector<CheckLine>& Lines);
// The job sheet: a line each, ticked or not ("[x] Runs and starts", "[ ] A working winch: there's no winch on
// it"), must-haves first, then "Extras:".
std::string Sheet(const std::vector<CheckLine>& Lines);

// One commission: the customer, the brief, how it is handed over, and where it has got to. The contract
// itself (its card, its date, its pay) is the contract book's (Sim/Contracts); this is what the book can't say.
struct Commission
{
	enum class EStep : uint8_t
	{
		Offered,   // on the board or heard over the CB
		Taken,     // the team is working on it
		Called,    // (collect) the team has told the customer it's ready: they are on their way
		Arrived,   // (collect) their rig is in the yard
		Accepted,  // the customer is happy with it (delivered: handed over; collected: loaded and strapped)
		Gone,      // over: paid, handed back, or the card came down
	};
	int Contract = 0;          // its contract's id in the book
	int N = 0;                 // 1, 2, 3 ... in the order dealt
	ECustomer Who = ECustomer::Working;
	EHandover How = EHandover::Deliver;
	std::string Kind;
	std::string Person, What, At, Reason;
	std::string PlaceName;     // delivered: the customer's place, as the map names it
	double X = 0, Z = 0;       // delivered: where (sim m); collected: the yard
	std::string Rig;           // collected: the rig they come with (CommissionTuning::Rigs)
	std::vector<BriefItem> Items;
	int Base = 0;              // what it pays as posted, before extras (pounds)
	EStep Step = EStep::Offered;
	double StepAt = 0;         // the contract clock when it got to this step
	std::string Truck;         // the truck handed over (its actor name), once accepted
	int Price = 0;             // what the customer agreed to pay (Base plus the extras met)
	std::string Told;          // what the customer last said was short

	bool operator==(const Commission& O) const;
	// "Morag Galbraith, a hill farmer"
	std::string Customer() const;
	// The card's title: "Commission: a Ranger for Morag Galbraith".
	std::string Title(const std::string& KindName) const;
	// The card's brief: who wants what, why, the must-haves and extras, the pay, and the handover.
	std::string Brief(const std::string& KindName) const;
	// What it pays with every extra met.
	int Most(const CommissionTuning& T) const;
	// What it pays with these lines checked: its base and each extra met.
	int PriceFor(const std::vector<CheckLine>& Lines, const CommissionTuning& T) const;

	std::string Save() const;
	bool Load(const std::string& Line);
};
const char* StepWord(Commission::EStep S);

// A new commission from the seed and the deal's number: its customer, kind, brief and handover. ListPrice:
// each kind's list price (Data/Contracts/prices.json kinds); TierOpen: the highest tier the team can take;
// bCanCollect(kind's rig): whether the game can stand that rig (a kind not in the game yet). False if nothing
// fits.
bool DealCommission(const CommissionTuning& T, uint32_t Seed, int N, int TierOpen, const std::map<std::string, int>& ListPrice,
	const std::vector<std::string>& CanCollect, Commission& Out);
// The tier a commission is offered at.
int TierOf(const CommissionTuning& T, const Commission& C);
// The kinds the team is after and hasn't a truck of: every taken commission's kind not in Owned that can be
// found as a wreck (CommissionTuning::LeadKinds).
std::vector<std::string> Wanted(const std::vector<Commission>& All, const std::vector<std::string>& Owned, const CommissionTuning& T);

// The way a customer's rig drives off (and in): a few points along the way out of the yard, and a simple
// driver that follows them (Loop/UDICommissionSubsystem drives the rig with it through ADITruck's controls).
struct P2
{
	double X = 0, Z = 0;
};
// The way nearest From, walked from its nearest point for Length m, along whichever end is longer (the way out
// of a yard is the way that leads somewhere). Points every Step m. Empty if there is no way.
std::vector<P2> PathOut(const std::vector<std::vector<P2>>& Ways, P2 From, double Length, double Step = 10);
struct DriveCmd
{
	double Throttle = 0, Brake = 0, Steer = 0;   // 0..1, 0..1, -1..1 (+ right)
	bool bDone = false;                          // at the path's end
};
struct FollowTuning
{
	double Look = 9;        // m ahead along the path it steers for
	double Speed = 6;       // m/s it drives at on the straight
	double TurnSpeed = 3;   // m/s through a tight turn
	double SteerGain = 1.6; // steer for a radian off
	double End = 6;         // m from the last point counts as there
};
// One step of the driver: At its place, Fwd and Right its unit facing and right (on the ground), Speed (m/s,
// + forward). Along: how far along the path it has got (kept by the caller, starts 0).
DriveCmd Follow(const std::vector<P2>& Path, P2 At, P2 Fwd, P2 Right, double Speed, double& Along, const FollowTuning& T = FollowTuning());
} // namespace DeadIronLoop

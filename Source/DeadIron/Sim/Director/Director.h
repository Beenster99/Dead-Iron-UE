// The job director, plain C++ (Docs/Director.md). It deals the estate's work: which contract, where, and
// when, from the game's seed, so every game is different and every machine (and a saved game) agrees.
//
// Ported from Dead Iron's dealSites (src/sim/rumours.ts at 64766a9), which dealt a game's wrecks to places
// from its pool. Here the pool is Sites.h's and the director keeps dealing as the game goes on:
//   - Board: cards for the shed's noticeboard, a few up at once, a new one some time after one goes;
//   - CB:    call-ins on the radio, one every while, the caller somewhere out on the estate;
//   - Chance: something on the way, dealt out ahead of where the team is and posted only when someone
//            comes upon it (Encounter); gone again if nobody does.
// Each deal says the contract type (a row of Data/Contracts/types.json), the place, the caller's truck
// (her kind, the condition the fixing deals her, the recovery job she is) and its own luck (the stream
// its call-in's words and skew come from). The Unreal side (Source/DeadIron/Director) stands her truck,
// posts the offer through UDIContractSubsystem::HostPost, and tells the director when it ends.
//
// Times are seconds of play on the contracts' clock (UDIContractSubsystem::Now); places are sim metres.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "Director/Sites.h"

namespace DeadIronDirector
{
enum class Source : uint8_t
{
	Board,
	CB,
	Chance,
	Count
};
const char* SourceName(Source S);

// Dead Iron's small random stream (rumours.ts stream): the same seed, the same numbers, 0..1.
class Stream
{
public:
	explicit Stream(uint32_t Seed);
	double Next();
	int Pick(int N) { return N <= 0 ? 0 : int(Next() * N) % N; }
	// -1 .. 1
	double Signed() { return Next() * 2.0 - 1.0; }

private:
	uint32_t S;
};
// A seed from a seed and a number (a deal's own luck from the game's seed and the deal's number).
uint32_t Mix(uint32_t Seed, uint32_t N);

// How a wreck lies where it's dealt (a type's "lies", Docs/Wreck.md): in a barn, in the trees, half buried,
// in sections, burnt out or flooded. Only at its spots (and, with Setting, where the caller's setting is that:
// "trees"); a Condition other than the type's for her engine and systems (a flooded one's "drowned").
struct LieRule
{
	std::string Lie;
	std::vector<Spot> Spots;
	std::string Setting;
	double Weight = 1;
	std::string Condition;
};

// (Closing the game loop L1, Docs/Loop.md "Capability jobs") A harder form of a type that asks for kit:
// a heavier truck, deeper in, a longer pull. Dealt for a share of the type's deals (DealTuning::CapShare),
// leaning to forms the team's fleet can do. Needs are Sim/Loop/Capability.h's Need texts.
struct Variant
{
	std::string Id;
	int Tier = 1;                        // not dealt before this tier is open
	std::vector<std::string> Kinds;      // what the caller's truck is (none: the type's)
	std::vector<std::string> Conditions; // how it's found (none: the type's)
	std::vector<std::string> Needs;      // what the job asks of the truck that does it
	double PayBy = 1;                    // times the type's pay
	double Weight = 1;
	std::string Words;                   // a line for the card ("Sunk to the axles: it'll want a big winch.")
	std::string When;                    // "" any time; "snow": only while snow lies
};

// How a contract type is dealt (Data/Director/director.json "types").
struct TypeRule
{
	std::string Type;                 // the row in Data/Contracts/types.json
	int Tier = 1;
	std::vector<Spot> Spots;          // the places it goes to
	bool From[int(Source::Count)] = {false, false, false};
	double Weight = 1;
	std::vector<std::string> Conditions;  // how her truck is found (Sim/Fix Conditions()); one is dealt
	std::string Job;                  // a recovery job she is: "", "bogged", "edge", "hill"
	std::vector<std::string> Kinds;   // what she is (vehicle kinds); one is dealt
	std::vector<std::string> Goals;   // what must be true of her: running, upright, stopped, at, home, found
	std::vector<LieRule> Lies;        // a wreck's: how she may lie (one that fits her place is dealt)
	std::vector<std::string> Needs;   // (L1) what every one of these asks of the truck that does it
	std::string Words;                // (L1) a line for the card with those needs
	std::vector<Variant> Variants;    // (L1) its harder forms that ask for kit
	const Variant* FindVariant(const std::string& Id) const;
};

struct DealTuning
{
	int Open[int(Source::Count)] = {3, 2, 2};       // at most this many of each live at once
	double Every[int(Source::Count)] = {300, 480, 240};   // seconds of play between new ones (times 0.6..1.4)
	double FirstCB = 180;           // the first call-in this long after the game starts
	double Apart = 300;             // live deals at least this far apart
	double PlayerClear = 250;       // board and CB deals not this near anyone
	double ChanceNear[2] = {350, 900};   // chance deals this far from the player they are dealt for
	double ComeUpon = 80;           // a chance deal is come upon this near
	double ChanceGone = 1500;       // ... and goes, if nobody came, once everyone is this far
	double ChanceLife = 600;        // ... and it has stood this long
	double TierFar[5] = {1800, 3000, 4500, 6500, 9000};   // the farthest from the yard, by tier
	int Recent = 12;                // a place isn't dealt again until this many others have been
	double CBFar = 1;               // the CB's call-ins reach this times a tier's reach (the shed's base CB)
	// (L1) The share of a type's deals dealt as one of its variants: when no truck of the team's could do
	// any of them, and when one could. A variant the fleet can do weighs FleetBias times one it can't.
	double CapShare[2] = {0.2, 0.4};
	double FleetBias = 3;
};

// What the team's shed upgrades add to the dealing (Docs/Upgrades.md): set by the game, not saved (the
// upgrades are, and set it again on load).
struct DealExtras
{
	int Open[int(Source::Count)] = {0, 0, 0};          // more of a source live at once (the second noticeboard)
	double EveryTimes[int(Source::Count)] = {1, 1, 1}; // new ones sooner (the phone line)
	double CBFar = 1;                                   // call-ins from further off (the base CB)
};

struct Deal
{
	int N = 0;               // 1, 2, 3 ... in the order dealt
	std::string Type;
	Source From = Source::Board;
	int Site = -1;           // into the pool
	std::string Kind, Condition, Job;
	std::string Lie;         // a wreck's lie (LieRule), "" for any other
	// Where the call-in's wedge is from: the yard, or the cab it was taken in out on the estate (HeardFrom).
	bool bHeardAway = false;
	double FromX = 0, FromZ = 0;
	double Dealt = 0;        // seconds of play
	uint32_t Luck = 0;       // its own stream's seed
	int Contract = 0;        // the contract's id once posted (a chance deal waits to be come upon)
	std::string Variant;     // (L1) the type's harder form dealt (TypeRule::Variants), "" for the plain job
	std::string For;         // who asked for it ("standing:3": a run of standing work), "" the director's own
	bool bEnded = false;
	double EndedAt = 0;
};

class Director
{
public:
	bool Read(const DeadIronSim::Json& J, std::string* Error = nullptr);
	bool Load(const std::string& Path, std::string* Error = nullptr);

	// A new game: the seed and the pool (FindSites). Clears every deal.
	void Begin(uint32_t Seed, std::vector<Site> Pool, Point Yard);
	uint32_t Seed() const { return GameSeed; }

	// Host, every few seconds: deals what is due and returns the new deals (their Contract still 0), for
	// the game to stand and (but for chance) post. Players: where everyone is. TierOpen: the board's tier.
	std::vector<Deal> Step(double Now, const std::vector<Point>& Players, int TierOpen);
	// Chance deals not yet posted that someone is now within ComeUpon of (their numbers).
	std::vector<int> ComeUpon(const std::vector<Point>& Players) const;
	// Chance deals nobody came to that should go now (their numbers; the game removes the trucks and
	// calls Ended).
	std::vector<int> Stale(double Now, const std::vector<Point>& Players) const;

	void Posted(int N, int ContractId);
	// A call-in taken in a cab out on the estate: its wedges are given from there from now on.
	void HeardFrom(int N, Point At);
	// Where a deal's call-in wedges are from (the yard, or where it was taken).
	Point FromOf(const Deal& D) const { return D.bHeardAway ? Point{D.FromX, D.FromZ} : YardAt; }
	// Its contract is over (done, expired, lost, withdrawn), or a chance deal went unseen.
	void Ended(int N, double Now);

	const std::vector<Deal>& All() const { return Deals; }
	const Deal* Find(int N) const;
	const Deal* FindByContract(int ContractId) const;
	int Live(Source S) const;
	const std::vector<Site>& Pool() const { return Sites; }
	const Site* SiteOf(const Deal& D) const { return D.Site >= 0 && D.Site < int(Sites.size()) ? &Sites[size_t(D.Site)] : nullptr; }
	const TypeRule* Rule(const std::string& Type) const;
	const std::vector<TypeRule>& Rules() const { return Types; }
	const DealTuning& Tuning() const { return Tune; }
	// The upgrades' extras over director.json's own numbers (the same extras again changes nothing).
	void SetExtras(const DealExtras& E);
	// (Game loop L2, Docs/Loop.md "Leads") The kinds the team's taken commissions are after and it hasn't a
	// truck of: a rumoured wreck (a type with lies) is dealt as one of them Chance of the time, and wreck types
	// are Weight times as likely while there are any. Not saved: the game sets it again as commissions change.
	void SetLeads(const std::vector<std::string>& Kinds, double Chance = 0.6, double Weight = 2.0);
	const std::vector<std::string>& Leads() const { return LeadKinds; }
	// How the pool is found (director.json "sites"), for FindSites.
	const SiteTuning& PlaceTuning() const { return SiteTune; }

	// What a save keeps (the seed, the clocks, every deal), as JSON text; Restore after Begin with the
	// same pool. False if it doesn't read (the director is left as Begin made it).
	std::string Save() const;
	bool Restore(const std::string& Text);

	// The deal it would make now for a source (the tests, and the hands-off run's own call-in): Type ""
	// picks one as Step does. False if nothing fits.
	// Variant: "" deal one as Step does, "-" the plain job, else that variant. For: Deal::For.
	bool DealNow(Source From, double Now, const std::vector<Point>& Players, int TierOpen, const std::string& Type, Deal& Out,
		const std::string& Variant = std::string(), const std::string& For = std::string());

	// (L1) Whether a truck of the team's can do a list of needs (the game sets it; none: it can't). Not saved.
	void SetFleetCan(std::function<bool(const std::vector<std::string>&)> Fn) { FleetCan = std::move(Fn); }
	// (L1) Whether snow lies on the estate now (a variant "when": "snow" is dealt only then). Not saved.
	void SetSnowLying(bool b) { bSnowLying = b; }
	const Variant* VariantOf(const Deal& D) const;

private:
	std::vector<TypeRule> Types;
	DealTuning Tune, BaseTune;
	SiteTuning SiteTune;
	std::vector<Site> Sites;
	Point YardAt;
	uint32_t GameSeed = 1;
	int Dealt = 0;
	bool bStarted = false;
	double Next[int(Source::Count)] = {0, 0, 0};
	std::vector<Deal> Deals;
	std::vector<int> RecentSites;
	std::vector<std::string> LeadKinds;
	double LeadChance = 0.6, LeadWeight = 2.0;
	std::function<bool(const std::vector<std::string>&)> FleetCan;
	bool bSnowLying = false;

	bool Can(const std::vector<std::string>& Needs) const { return FleetCan && FleetCan(Needs); }
	// The variant to deal for a rule ("" the plain job), from its own stream.
	std::string PickVariant(const TypeRule& R, int TierOpen, uint32_t Luck) const;
	bool PickSite(const TypeRule& R, Source From, const std::vector<Point>& Players, Stream& Luck, int& Out) const;
	bool Fits(const Site& S, const TypeRule& R, Source From, const std::vector<Point>& Players) const;
	void Prune(double Now);
};
} // namespace DeadIronDirector

// CLOSING THE GAME LOOP, stage L1 (Docs/Loop.md "Standing work"), plain C++17 with no Unreal types.
//
// A truck the team keeps can hold a regular arrangement with a caller: recovery cover for a hill farm, the
// forestry's broken-down wagons towed home, a plant hire firm's low-loader moves. The person (9 Dec 2026,
// the plan's question 1): yes, as long as you still drive every run yourself. So nothing earns by itself:
//
//   - An arrangement is offered as a card on the board (Offer::Standing "offer:<kind>"), with what the truck
//     that holds it needs. Taking it agrees it: the team's truck that can do it (the yard's own restoration
//     first, one that holds nothing else) holds it, and the card comes off the board (Book::Close).
//   - Each run is a job like any other, dealt by the job director for the arrangement (Deal::For
//     "standing:<id>"), posted on the board as the arrangement's, paid per run (better than a one-off) and
//     driven by the team. A run comes round every EveryMinutes of play (sooner while snow lies, for winter
//     work), the next one counted from when the last ended.
//   - It ends when its truck is sold or sent away, or lapses after Misses runs in a row are missed (left on
//     the board until they went, or lost): the caller finds someone else. Nothing else is lost.
//   - A truck holds one arrangement at a time; the team holds at most MostHeld.
//
// The host keeps this (Loop/UDILoopSubsystem), saved in the "loop" section beside the trucks' histories.
// SimTest/Loop checks it.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}
namespace DeadIronContracts
{
struct Offer;
}

namespace DeadIronLoop
{
// A kind of arrangement (Data/Loop/loop.json "standing" "kinds").
struct StandingKind
{
	std::string Id, Name, Caller, About;
	int Tier = 1;
	std::vector<std::string> Needs;   // what the truck that holds it must be able to do (Need texts)
	std::string Type;                 // each run's contract type (a director rule's, Data/Director/director.json)
	std::string Variant;              // the run's variant of that type ("" the plain job)
	int RunPay = 0;                   // each run's pay (the Economy level's pay share on top)
	double EveryMinutes = 60;         // minutes of play from one run's end to the next
	double SnowEveryMinutes = 0;      // ... while snow lies (0: the same)
	double Weight = 1;
};

struct StandingTuning
{
	std::vector<StandingKind> Kinds;
	double OfferEveryMinutes = 45;    // a new arrangement offered this long after the last (times 0.75..1.25)
	double FirstOfferMinutes = 30;    // the first this long into a game
	double BoardMinutes = 90;         // an arrangement's card stays on the board this long
	int MostHeld = 3;                 // the team holds at most this many
	int Misses = 2;                   // runs missed in a row before the caller finds someone else
	double RetryMinutes = 0.5;        // a run that couldn't be dealt is tried again this soon
	double FleetBias = 3;             // a kind the fleet can hold weighs this times one it can't
	bool Load(const DeadIronSim::Json& J);
	const StandingKind* Find(const std::string& Id) const;
};

struct Arrangement
{
	int Id = 0;
	std::string Kind;
	std::string Truck;        // the truck that holds it (actor name)
	std::string TruckTitle;   // "Ranger"
	double Since = 0;         // seconds of play (the contracts' clock)
	double NextRun = 0;
	int Run = 0;              // the contract of the run out now (0: none)
	int Runs = 0, Missed = 0, Earned = 0;
	bool bEnded = false;
	double EndedAt = 0;
	std::string EndedWhy;
	bool operator==(const Arrangement& O) const;
};

class Standing
{
public:
	StandingTuning Tune;

	// Offers. Whether a new arrangement's card is due now (Open: arrangement cards on the board now;
	// TierOpen: the board's tier; Can: whether the fleet has a free truck that can do a list of needs).
	// The kind to offer, "" for none; the next offer is counted from now either way once one is offered.
	std::string OfferDue(double Now, int Open, int TierOpen, const std::function<bool(const std::vector<std::string>&)>& Can, uint32_t Seed) const;
	void Offered(double Now, uint32_t Seed);
	// The card for a kind (Offer::Standing "offer:<kind>"; Type "standing"; no goals: taking it agrees it).
	static DeadIronContracts::Offer CardFor(const StandingKind& K, double BoardMinutes);
	// "offer:<kind>" -> the kind's id ("" if it isn't one).
	static std::string OfferedKind(const std::string& Standing);

	// Agreed: Truck holds a Kind from Now. Its id (0: the kind is unknown, the truck holds one already, or
	// the team holds as many as it may).
	int Agree(const std::string& Kind, const std::string& Truck, const std::string& TruckTitle, double Now);
	// Runs due now (their ids): no run out, the time come round.
	std::vector<int> RunsDue(double Now) const;
	// A run was posted for it as contract ContractId (0: it couldn't be dealt; tried again soon).
	void RunPosted(int Id, int ContractId, double Now);
	// Its run ended: done (paid Paid, bonus included) or missed (expired, lost, withdrawn). bSnow: snow lies
	// (the next run comes round sooner for winter work).
	void RunEnded(int Id, bool bDone, int Paid, double Now, bool bSnow);
	// A truck has gone (sold, sent away): what it held ends. Why: "you sold the Ranger".
	void TruckGone(const std::string& Truck, double Now, const std::string& Why);
	// "standing:<id>" for a run's offer and deal; back to the id (0: not one).
	static std::string RunKey(int Id);
	static int RunId(const std::string& Key);

	const std::vector<Arrangement>& All() const { return List; }
	const Arrangement* Find(int Id) const;
	const Arrangement* HeldBy(const std::string& Truck) const;
	int Held() const;
	double NextOffer() const { return OfferAt; }

	// For a run's card: "Standing work for Glen farm, as agreed with Morag: the Ranger's arrangement, run 4."
	std::string RunWords(const Arrangement& A) const;
	// For the truck's sheet and the sale: "Holds recovery cover for Glen farm: £150 a run, 3 runs, £450 so far."
	std::string HoldWords(const Arrangement& A) const;

	// As text (lines of words, Sim/Loop/Words.h) for the save; Load replaces what is here.
	std::string Save() const;
	bool Load(const std::string& Text);

private:
	std::vector<Arrangement> List;
	int NextId = 1;
	double OfferAt = -1;   // seconds of play; -1: not yet set (the first offer is FirstOfferMinutes in)
	Arrangement* Mutable(int Id);
};
} // namespace DeadIronLoop

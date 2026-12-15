// Contracts, plain C++ (Docs/Contracts.md): paid work for the team. A contract is offered (on the
// shed's noticeboard, over the CB, or come upon by chance), taken by anyone on the team, worked, checked
// against what is true in the world, and paid into the team's one purse. The purse buys vehicles and
// the shed's upgrades.
//
// A duration is two clocks: how long a card stays offered (BoardSeconds), and how long there is to
// finish once it's taken (WorkSeconds). Done early pays a bonus; past the clock it is late and pays
// less the later it gets; far past it is lost. Tiers 1 to 5 open as the team's reputation grows.
//
// Times are seconds of play on the book's own clock (Book::Clock: it runs while the game runs, whatever
// the day length, and is saved). Places are sim
// metres (x east, z south). Money is whole pounds. Everything here is the host's state: the Unreal side
// (Source/DeadIron/Contracts) steps it, replicates what players see and saves it.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronContracts
{
enum class Source { Board, CB, Chance };
enum class Stage { Offered, Taken, Done, Late, Lost, Expired, Withdrawn };

const char* Name(Source S);
const char* Name(Stage S);
bool Parse(const std::string& S, Source& Out);
bool Parse(const std::string& S, Stage& Out);

// One thing that must be true for a contract to be done. All of a contract's goals must hold together.
struct Goal
{
	// "running" | "upright" | "stopped" | "at" | "home" | "fixed" | "delivered" | "found" | "custom"
	std::string Kind;
	// Whom it is about: a truck's contract tag, or an item's id for "delivered".
	std::string Who;
	// For "at" and "delivered": the place and how near (m).
	double X = 0.0, Z = 0.0, R = 0.0;
	// "fixed": the condition's id. "custom": a key the poster answers.
	std::string Arg;
};

// Where a CB caller may be: from a landmark, a bearing range (degrees from north, clockwise) and a
// distance range (m). The map draws it in place of a point.
struct Wedge
{
	double FromX = 0.0, FromZ = 0.0, BearingMin = 0.0, BearingMax = 0.0, DistMin = 0.0, DistMax = 0.0;
};

struct Offer
{
	std::string Type; // a row of Data/Contracts/types.json
	Source From = Source::Board;
	int Tier = 1;
	std::string Title, Brief, Caller, PlaceName;
	double X = 0.0, Z = 0.0; // the true place (not shown for a CB call until she's found)
	bool bHasWedge = false;
	Wedge Where;
	int Pay = 0;
	// Parts the customer pays for at book price on top of Pay (the diesel conversion's kit): their new
	// price at the Fair level, whole pounds (0: none). Paid in full when the job is done, however late
	// (the parts were bought either way), times the level's prices (Tuning::PartsShare). The labour is Pay.
	int Parts = 0;
	double BoardSeconds = 0.0; // 0: offered until taken
	double WorkSeconds = 0.0;  // 0: no clock
	std::vector<Goal> Goals;
	std::string Seed; // the poster's own key
	// (Game loop L2, Docs/Loop.md "Stage L2": a commission) Never lost however late: past its clock it pays
	// less a little at a time down to its LateFloor (below 0: the book's own Tuning::LateFloor) and stays there.
	bool bNeverLost = false;
	double LateFloor = -1.0;
	// (Closing the game loop L1, Docs/Loop.md) What the job asks of the truck that does it, in the forms
	// Sim/Loop/Capability.h's Need reads ("crane:2000", "tow:7000", "winch"); none for most work. The board
	// shows them and Book::Take refuses a card no truck of the team's can do (SetCanDo).
	std::vector<std::string> Needs;
	// A run of standing work (Sim/Loop/Standing.h): the arrangement's id ("standing:3"), "" for other work.
	std::string Standing;
};

struct Contract
{
	int Id = 0;
	Offer What;
	Stage At = Stage::Offered;
	double Posted = 0.0, Taken = 0.0, Ended = 0.0;
	int Paid = 0;
	std::string TakenBy;
	// (L1) The team's truck it was done with, as a person says it ("the Colossus you dragged out of the
	// bog"), and what that added to the pay (the own-restoration bonus, IFacts::CreditFor). Saved.
	std::string WorkedWith;
	int Bonus = 0;
};

// What the world answers when goals are checked.
// What the world says of the team's truck that did a job, once its goals hold (L1, Docs/Loop.md).
struct Credit
{
	std::string Truck;   // as a person says it ("the Ranger", "the Colossus you dragged out of the bog"); "" none
	double PayShare = 0; // more pay, as a share of what the job pays (the own-restoration bonus)
	int Rep = 0;         // more reputation
	std::string Why;     // the ledger's line for the extra ("Your own restoration")
};

struct IFacts
{
	virtual bool Holds(const Contract& C, const Goal& G) const = 0;
	// Asked once, when a contract's goals all hold, before it is paid. (Default: nobody in particular.)
	virtual Credit CreditFor(const Contract&) const { return Credit(); }
	virtual ~IFacts() = default;
};

// A line of the purse's book: pay in (positive) or a charge (negative).
struct LedgerLine
{
	std::string Id, Label;
	int Amount = 0;
	double Time = 0.0;
};

// The numbers (Data/Contracts/tuning.json).
struct Tuning
{
	int StartPurse = 0;
	double EarlyBonus = 0.2;  // the most a job done at once adds, as a share of its pay
	double LateFloor = 0.5;   // what a job pays at the very end of its lateness
	double LostAfter = 1.5;   // times the work clock: past this it is lost
	int RepLost = 1;          // reputation a lost contract costs
	std::vector<int> RepPerTier = {1, 2, 3, 5, 8};      // reputation a done contract of each tier gives
	std::vector<int> TierAt = {0, 4, 12, 26, 48};       // the reputation each tier opens at
	int MostTaken = 4;        // how many contracts the team may hold at once
	// (The Economy setting, Contracts/Economy.h: set from the game's level, not tuning.json.)
	double PayShare = 1.0;    // times every contract's pay, when it is posted (to the nearest £5)
	double PartsShare = 1.0;  // times the parts a customer pays for at book price (the level's prices)
	int Rent = 0;             // the yard's rent, taken every RentSeconds of the book's clock (0: none)
	double RentSeconds = 7.0 * 3600.0;
	static Tuning Read(const DeadIronSim::Json& J);
};

// A contract type's standing facts (Data/Contracts/types.json): what a poster starts an offer from.
struct TypeDef
{
	std::string Id, Name, About;
	int Tier = 1;
	int Pay = 0;
	double BoardMinutes = 0.0, WorkMinutes = 0.0; // minutes of play
	// "partsAtBook": the parts the customer pays for at book price, as {kind, places}: the parts book's
	// part for each place of that kind (Shop::Catalogue::ForPlace), new. Pay is then the labour only.
	std::string PartsKind;
	std::vector<std::string> PartsPlaces;
};
std::vector<TypeDef> ReadTypes(const DeadIronSim::Json& J);
const TypeDef* FindType(const std::vector<TypeDef>& Types, const std::string& Id);
// An offer started from a type: its tier, pay and both clocks (minutes to seconds), the type's name as title.
Offer FromType(const TypeDef& T, Source From);

// What a contract pays if it is done `Worked` seconds after it was taken (0 when lost). The labour only:
// parts at book price are PartsDue.
int PayFor(const Offer& O, double Worked, const Tuning& T);
// What the customer pays for the parts at book price on the game's level (0: none).
int PartsDue(const Offer& O, const Tuning& T);
// Whether `Worked` seconds is late, and whether it is lost.
bool IsLate(const Offer& O, double Worked);
bool IsLost(const Offer& O, double Worked, const Tuning& T);

// The host's whole state.
class Book
{
public:
	explicit Book(const Tuning& T = Tuning());
	void SetTuning(const Tuning& T) { Tune = T; }
	// A new game on T (its Economy level's numbers): the purse at T's start money, the level remembered
	// as an Award (EconomyAward), so a saved game keeps it. Only on a book nothing has happened in yet.
	bool Begin(const Tuning& T, const std::string& EconomyId);
	const Tuning& GetTuning() const { return Tune; }

	// Posts an offer; returns its id, or 0 if its tier isn't open yet (unless bEvenIfLocked).
	int Post(const Offer& O, double Now, bool bEvenIfLocked = false);
	// The team takes an offered contract. False (and why, in words) if it's gone or the team holds too many.
	bool Take(int Id, const std::string& By, double Now, std::string* Why = nullptr);
	// The poster changes where an open contract is thought to be and what it pays (a CB caller asked
	// for another clue: a narrower wedge, a little less pay). Offered or taken ones only.
	bool Amend(int Id, const Wedge& Where, int NewPay);
	// The poster rewrites an open contract's brief (a wreck's weather outlook, Docs/Loop.md "Weather windows").
	// Offered or taken ones only; false if it is the same.
	bool Rebrief(int Id, const std::string& Brief);
	// The poster holds an offer on the board Seconds longer (a wreck the weather has shut off waits for its
	// window). Offered ones with a board clock only.
	bool Hold(int Id, double Seconds);
	// The poster takes an untaken offer away.
	bool Withdraw(int Id, double Now);
	// (Game loop L2) The poster sets what an open contract pays (a commission's customer agreeing a price
	// once they have looked the truck over: its base and the extras met). Offered or taken ones only.
	bool Reprice(int Id, int NewPay);
	// The team gives a taken contract up: it counts as lost.
	bool GiveUp(int Id, double Now);
	// A taken contract the poster ends as done with nothing paid and no reputation (standing work agreed:
	// its card comes off the board, the runs are paid).
	bool Close(int Id, double Now);
	// (L1) Who answers whether the team can do an offer's needs: "" if a truck of the team's can, else
	// what is missing in words ("needs a crane (2 t)"). Take refuses an offer with needs it can't do. Not
	// saved: the game sets it.
	void SetCanDo(std::function<std::string(const Offer&)> Fn) { CanDo = std::move(Fn); }
	std::string MissingFor(const Offer& O) const { return CanDo && !O.Needs.empty() ? CanDo(O) : std::string(); }
	// Offers run out, taken contracts go late or are lost, done ones are paid. Returns how many changed.
	int Step(double Now, const IFacts& Facts);

	// The book's clock: seconds of play since the game began. The host adds each frame's time.
	double Clock() const { return Time; }
	void Advance(double Seconds) { if (Seconds > 0.0) Time += Seconds; }

	int Purse() const { return Money; }
	bool CanAfford(int Amount) const { return Amount <= Money; }
	// Something bought. False (and why) if the purse can't cover it; nothing is taken then.
	bool Charge(const std::string& Label, int Amount, double Now, std::string* Why = nullptr);
	// Money back for something returned (a part put back on the shelf).
	void Refund(const std::string& Label, int Amount, double Now);
	// Paid once: Id says what for. False if it was paid before.
	bool Award(const std::string& Id, const std::string& Label, int Amount, double Now);
	bool WasAwarded(const std::string& Id) const;
	const std::vector<std::string>& Awards() const { return Got; }
	// The rents taken so far (Tuning::Rent); Step takes the next when the clock passes it.
	int RentsTaken() const { return Rents; }

	int Reputation() const { return Rep; }
	// The highest tier on offer, 1..5.
	int TierOpen() const;
	// The reputation the next tier opens at (0: all open).
	int NextTierAt() const;

	// Settings > Debug, for testing (the person's ask, 2026-11-30): the purse up to Amount (a ledger line
	// says so), and the reputation up to the last tier's, so every tier is open. Never lowers either.
	void MaxPurse(int Amount, double Now);
	void MaxReputation();

	const std::vector<Contract>& All() const { return List; }
	const Contract* Find(int Id) const;
	int CountAt(Stage S) const;
	const std::vector<LedgerLine>& Ledger() const { return Lines; }
	// Counts up whenever anything a player can see changes.
	int Version() const { return Changes; }
	// Ended contracts older than this many are forgotten (the list stays short for replication).
	void Forget(int KeepEnded = 12);

	// The whole state as JSON text, and back (false and why if it doesn't read; the book is left as it was).
	std::string Save() const;
	bool Load(const std::string& Text, std::string* Why = nullptr);

private:
	Tuning Tune;
	std::vector<Contract> List;
	std::vector<LedgerLine> Lines;
	std::vector<std::string> Got;
	int Money = 0, Rep = 0, NextId = 1, Changes = 0, Rents = 0;
	double Time = 0.0;
	std::function<std::string(const Offer&)> CanDo;
	Contract* Mutable(int Id);
	void End(Contract& C, Stage S, double Now);
};

// A time left as a person reads it: "3 d 4 h", "2 h 10 min", "25 min", "under a minute".
std::string TimeLeft(double Seconds);
// Money as the board writes it: "£250", "-£40".
std::string Pounds(int Amount);
// A bearing (degrees from north, clockwise) as a person says it: "north-west".
std::string Compass(double Degrees);
// A distance as a person says it: "about 600 m", "about 1.5 km".
std::string Roughly(double Metres);
// What a wedge says in a line: "north-west of the yard, about 1.5 to 2 km".
std::string Describe(const Wedge& W, const std::string& From);
// The bearing and distance from one place to another (degrees from north, clockwise; m).
void BearingTo(double FromX, double FromZ, double X, double Z, double& Degrees, double& Metres);
// Whether a place lies inside a wedge.
bool Inside(const Wedge& W, double X, double Z);
} // namespace DeadIronContracts

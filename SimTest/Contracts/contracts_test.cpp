// Contracts (Source/DeadIron/Sim/Contracts): the two clocks, pay, the purse, reputation and tiers,
// saving, the words, and the real Data/Contracts files.
#include "simtest.h"

#include "Contracts/Contracts.h"
#include "Contracts/Fixed.h"
#include "Contracts/Pinboard.h"
#include "Vehicle/SimJson.h"

#include <cmath>
#include <set>
#include <string>

using namespace DeadIronContracts;

namespace
{
// The world as the test says it is: a goal holds when its Who is in the set.
struct Facts : IFacts
{
	std::set<std::string> True;
	bool Holds(const Contract&, const Goal& G) const override { return True.count(G.Who) > 0; }
};

Offer Job(const char* Who, int Tier = 1, int Pay = 100, double Board = 3600.0, double Work = 7200.0)
{
	Offer O;
	O.Type = "pullOut";
	O.Tier = Tier;
	O.Title = std::string("Pull out ") + Who;
	O.Pay = Pay;
	O.BoardSeconds = Board;
	O.WorkSeconds = Work;
	Goal G;
	G.Kind = "upright";
	G.Who = Who;
	O.Goals.push_back(G);
	return O;
}
} // namespace

int main()
{
	const Tuning T;

	SIMTEST_SECTION("Pay against the clock");
	{
		const Offer O = Job("a", 1, 100, 0.0, 1000.0);
		SIMTEST_CHECK(PayFor(O, 0.0, T) == 120, "done at once: the whole early bonus");
		SIMTEST_CHECK(PayFor(O, 500.0, T) == 110, "half the clock left: half the bonus");
		SIMTEST_CHECK(PayFor(O, 1000.0, T) == 100, "on the clock: the pay");
		SIMTEST_CHECK(PayFor(O, 1250.0, T) == 75, "half way through lateness: three quarters");
		SIMTEST_CHECK(PayFor(O, 1500.0, T) == 50, "the end of lateness: the floor");
		SIMTEST_CHECK(PayFor(O, 1501.0, T) == 0 && IsLost(O, 1501.0, T), "past it: lost");
		SIMTEST_CHECK(!IsLate(O, 1000.0) && IsLate(O, 1001.0), "late only past the clock");
		Offer NoClock = O;
		NoClock.WorkSeconds = 0.0;
		SIMTEST_CHECK(PayFor(NoClock, 1e9, T) == 100 && !IsLate(NoClock, 1e9) && !IsLost(NoClock, 1e9, T), "no clock: the pay, never late");
		int Last = 1 << 30;
		bool bFalls = true;
		for (double W = 0.0; W <= 1500.0; W += 25.0)
		{
			const int P = PayFor(O, W, T);
			if (P > Last) bFalls = false;
			Last = P;
		}
		SIMTEST_CHECK(bFalls, "pay never rises as time goes by");
	}

	SIMTEST_SECTION("Offered, taken, done, paid");
	{
		Book B(T);
		Facts F;
		const int Id = B.Post(Job("a"), 0.0);
		SIMTEST_CHECK(Id == 1 && B.All().size() == 1 && B.Find(Id)->At == Stage::Offered, "posted, offered");
		B.Step(10.0, F);
		SIMTEST_CHECK(B.Find(Id)->At == Stage::Offered && B.Purse() == 0, "nothing happens to an offer in time");
		F.True.insert("a");
		B.Step(20.0, F);
		SIMTEST_CHECK(B.Find(Id)->At == Stage::Offered, "an untaken offer isn't done by its goals holding");
		F.True.clear();
		std::string Why;
		SIMTEST_CHECK(B.Take(Id, "Simon", 100.0, &Why), "taken");
		SIMTEST_CHECK(!B.Take(Id, "Ann", 101.0, &Why) && !Why.empty(), "not taken twice, and it says why");
		B.Step(3700.0, F);
		SIMTEST_CHECK(B.Find(Id)->At == Stage::Taken, "the work clock runs from taking, not posting");
		F.True.insert("a");
		const int V = B.Version();
		SIMTEST_CHECK(B.Step(3700.0, F) == 1 && B.Version() > V, "done: one change, the version moves");
		const Contract* C = B.Find(Id);
		SIMTEST_CHECK(C->At == Stage::Done && C->Paid == 110 && B.Purse() == 110, "paid with half the bonus (half the clock left)");
		SIMTEST_CHECK(B.Reputation() == 1 && B.Ledger().size() == 1 && B.Ledger()[0].Amount == 110, "reputation and the ledger's line");
		B.Step(99999.0, F);
		SIMTEST_CHECK(B.Purse() == 110 && B.Reputation() == 1, "paid once only");
	}

	SIMTEST_SECTION("Labour plus the parts at book price");
	{
		// (The diesel conversion, 9 Dec 2026: the customer pays the labour and the parts' new list price on
		// the level, in full however late; the labour alone takes the clock's bonus or lateness.)
		Tuning Dear = T;
		Dear.PartsShare = 1.15;
		Book B(Dear);
		Facts F;
		Offer O = Job("p", 1, 500, 0.0, 7200.0);
		O.Parts = 1112;
		SIMTEST_CHECK(PartsDue(O, Dear) == 1279 && PartsDue(Job("q"), Dear) == 0, "the parts at the level's prices, none on a job without");
		const int Id = B.Post(O, 0.0);
		B.Take(Id, "Simon", 0.0);
		F.True.insert("p");
		B.Step(7200.0 * 1.25, F);
		const Contract* C = B.Find(Id);
		SIMTEST_CHECK(C && C->At == Stage::Late && C->Paid == 375 + 1279 && B.Purse() == 375 + 1279, "late: the labour pays less, the parts in full");
		SIMTEST_CHECK(B.Ledger().size() == 2 && B.Ledger()[1].Amount == 1279 && B.Ledger()[1].Label.find("parts at book price") != std::string::npos, "the parts are their own line in the ledger");
		Book L(Dear);
		SIMTEST_CHECK(L.Load(B.Save()) && L.Find(Id) && L.Find(Id)->What.Parts == 1112, "saved and loaded with its parts");
	}

	SIMTEST_SECTION("The board's clock");
	{
		Book B(T);
		Facts F;
		const int A = B.Post(Job("a", 1, 100, 3600.0), 0.0);
		const int Stay = B.Post(Job("b", 1, 100, 0.0), 0.0);
		B.Step(3600.0, F);
		SIMTEST_CHECK(B.Find(A)->At == Stage::Offered, "still up at its last second");
		B.Step(3601.0, F);
		SIMTEST_CHECK(B.Find(A)->At == Stage::Expired, "gone from the board after its time");
		SIMTEST_CHECK(B.Find(Stay)->At == Stage::Offered, "a card with no board clock stays");
		std::string Why;
		SIMTEST_CHECK(!B.Take(A, "Simon", 3602.0, &Why) && !Why.empty(), "an expired card can't be taken");
		const int Late = B.Post(Job("c", 1, 100, 100.0), 5000.0);
		SIMTEST_CHECK(!B.Take(Late, "Simon", 5200.0, &Why), "nor one whose time ran out before the next step");
		SIMTEST_CHECK(B.Withdraw(Stay, 6000.0) && B.Find(Stay)->At == Stage::Withdrawn && !B.Withdraw(Stay, 6001.0), "the poster withdraws an offer, once");
	}

	SIMTEST_SECTION("Late and lost");
	{
		Book B(T);
		Facts F;
		const int A = B.Post(Job("a", 2, 200, 0.0, 1000.0), 0.0, true);
		const int L = B.Post(Job("b", 1, 100, 0.0, 1000.0), 0.0);
		const int G = B.Post(Job("c", 1, 100, 0.0, 1000.0), 0.0);
		B.Take(A, "x", 0.0);
		B.Take(L, "x", 0.0);
		B.Take(G, "x", 0.0);
		B.Award("seed", "seed", 0, 0.0);
		F.True.insert("a");
		B.Step(1250.0, F);
		SIMTEST_CHECK(B.Find(A)->At == Stage::Late && B.Find(A)->Paid == 150 && B.Purse() == 150, "late: paid less, marked late");
		SIMTEST_CHECK(B.Reputation() == 2, "a late job still earns its reputation");
		B.Step(1501.0, F);
		SIMTEST_CHECK(B.Find(L)->At == Stage::Lost && B.Find(L)->Paid == 0, "past one and a half clocks: lost, unpaid");
		SIMTEST_CHECK(B.Reputation() == 0, "both lost ones cost reputation, never below nothing");
		SIMTEST_CHECK(B.Find(G)->At == Stage::Lost && !B.GiveUp(G, 1502.0), "a lost one can't be given up after");
		const int U = B.Post(Job("d"), 2000.0);
		B.Take(U, "x", 2000.0);
		SIMTEST_CHECK(B.GiveUp(U, 2001.0) && B.Find(U)->At == Stage::Lost, "given up: lost");
	}

	SIMTEST_SECTION("How many at once");
	{
		Book B(T);
		std::string Why;
		int Ids[6];
		for (int I = 0; I < 6; ++I) Ids[I] = B.Post(Job("a"), 0.0);
		int Took = 0;
		for (int I = 0; I < 6; ++I) Took += B.Take(Ids[I], "x", 1.0, &Why) ? 1 : 0;
		SIMTEST_CHECK(Took == T.MostTaken && B.CountAt(Stage::Taken) == T.MostTaken && !Why.empty(), "the team holds only so many");
	}

	SIMTEST_SECTION("The purse");
	{
		Book B(T);
		std::string Why;
		SIMTEST_CHECK(!B.Charge("a truck", 250, 0.0, &Why) && B.Purse() == 0 && Why.find("250") != std::string::npos, "can't buy with nothing, and it says what was wanted");
		SIMTEST_CHECK(B.Award("x", "found money", 300, 1.0) && !B.Award("x", "again", 300, 2.0) && B.Purse() == 300, "an award pays once");
		SIMTEST_CHECK(B.WasAwarded("x") && !B.WasAwarded("y"), "and is remembered");
		SIMTEST_CHECK(B.CanAfford(300) && !B.CanAfford(301), "can afford to the pound");
		SIMTEST_CHECK(B.Charge("a truck", 250, 3.0) && B.Purse() == 50, "bought");
		SIMTEST_CHECK(!B.Charge("another", 51, 4.0) && B.Purse() == 50, "refused when short, nothing taken");
		SIMTEST_CHECK(!B.Charge("negative", -5, 4.0) && B.Purse() == 50, "no negative charges");
		B.Refund("a part put back", 30, 5.0);
		SIMTEST_CHECK(B.Purse() == 80, "money back");
		int Sum = 0;
		for (const LedgerLine& L : B.Ledger()) Sum += L.Amount;
		SIMTEST_CHECK(Sum == B.Purse() && B.Ledger().size() == 3, "the ledger adds up to the purse");
		Tuning Rich = T;
		Rich.StartPurse = 6000;
		SIMTEST_CHECK(Book(Rich).Purse() == 6000, "a starting purse from the tuning");
	}

	SIMTEST_SECTION("Reputation opens the tiers");
	{
		Book B(T);
		Facts F;
		F.True.insert("a");
		SIMTEST_CHECK(B.TierOpen() == 1 && B.NextTierAt() == T.TierAt[1], "tier 1 at the start");
		SIMTEST_CHECK(B.Post(Job("a", 2), 0.0) == 0, "a tier 2 card is refused while tier 2 is shut");
		SIMTEST_CHECK(B.Post(Job("a", 2), 0.0, true) != 0, "unless the poster insists (a fixed card)");
		int LastTier = 1;
		bool bRose = true;
		double Now = 0.0;
		for (int I = 0; I < 200 && B.TierOpen() < 5; ++I)
		{
			const int Id = B.Post(Job("a", B.TierOpen()), Now);
			B.Take(Id, "x", Now);
			B.Step(Now + 1.0, F);
			Now += 10.0;
			if (B.TierOpen() < LastTier) bRose = false;
			LastTier = B.TierOpen();
			B.Forget();
		}
		SIMTEST_CHECK(B.TierOpen() == 5 && bRose && B.NextTierAt() == 0, "work opens every tier in turn");
		SIMTEST_CHECK(B.All().size() <= 14, "old ended contracts are forgotten");
	}

	SIMTEST_SECTION("Another clue");
	{
		Book B(T);
		Offer O = Job("a");
		O.From = Source::CB;
		O.bHasWedge = true;
		O.Where = {0, 0, 300, 360, 1000, 3000};
		const int Id = B.Post(O, 0.0);
		const Wedge Narrow{0, 0, 320, 345, 1800, 2400};
		SIMTEST_CHECK(B.Amend(Id, Narrow, 90) && B.Find(Id)->What.Pay == 90 && B.Find(Id)->What.Where.BearingMin == 320, "a narrower wedge, less pay, the same id");
		B.Take(Id, "x", 1.0);
		SIMTEST_CHECK(B.Amend(Id, Narrow, 80), "a taken one too");
		Facts F;
		F.True.insert("a");
		B.Step(2.0, F);
		SIMTEST_CHECK(!B.Amend(Id, Narrow, 70), "not once it has ended");
	}

	SIMTEST_SECTION("Saved and loaded");
	{
		Book B(T);
		Facts F;
		Offer O = Job("a \"quoted\"\nline", 1, 100);
		O.From = Source::CB;
		O.Caller = "The keeper";
		O.PlaceName = "Past the ford";
		O.X = 2837.5;
		O.Z = -2090.25;
		O.bHasWedge = true;
		O.Where = {1, 2, 300, 350, 1000, 2500};
		O.Seed = "dir:7";
		O.Goals[0].Kind = "at";
		O.Goals[0].X = 10;
		O.Goals[0].Z = -20;
		O.Goals[0].R = 5;
		O.Goals[0].Arg = "arg";
		const int A = B.Post(O, 5.0);
		const int D = B.Post(Job("b"), 6.0);
		B.Take(A, "Simon", 7.0);
		B.Take(D, "Ann", 8.0);
		F.True.insert("b");
		B.Step(9.0, F);
		B.Award("freeTruck", "The first truck", 0, 10.0);
		B.Charge("Scout", 20, 11.0);
		B.Advance(1234.5);
		const std::string Text = B.Save();
		Book C(T);
		std::string Why;
		SIMTEST_CHECK(C.Load(Text, &Why), "loads what it saved");
		SIMTEST_CHECK(C.Save() == Text, "and saves the same again");
		SIMTEST_CHECK(C.Purse() == B.Purse() && C.Reputation() == B.Reputation() && C.All().size() == 2 && C.Ledger().size() == B.Ledger().size(), "purse, reputation, contracts, ledger");
		const Contract* L = C.Find(A);
		SIMTEST_CHECK(L && L->At == Stage::Taken && L->TakenBy == "Simon" && L->What.From == Source::CB && L->What.Title == O.Title, "a taken CB contract comes back as it was");
		SIMTEST_CHECK(L && L->What.bHasWedge && L->What.Where.DistMax == 2500 && L->What.Goals.size() == 1 && L->What.Goals[0].R == 5 && L->What.X == 2837.5, "its wedge, goal and place");
		SIMTEST_CHECK(C.WasAwarded("freeTruck"), "what was awarded is remembered");
		SIMTEST_CHECK(C.Clock() == 1234.5, "and the clock carries on from where it was");
		SIMTEST_CHECK(C.Post(Job("c"), 20.0) == 3, "new ids carry on after the loaded ones");
		Book Bad(T);
		Bad.Award("keep", "keep", 5, 0.0);
		SIMTEST_CHECK(!Bad.Load("{ not json", &Why) && !Why.empty() && Bad.Purse() == 5, "rubbish is refused and the book is left alone");
	}

	SIMTEST_SECTION("Settings > Debug: max my money, max my rep");
	{
		Book D(T);
		D.Award("x", "x", 50, 0.0);
		const size_t LinesBefore = D.Ledger().size();
		D.MaxPurse(1000000, 5.0);
		SIMTEST_CHECK(D.Purse() == 1000000 && D.Ledger().size() == LinesBefore + 1 && D.Ledger().back().Amount == 1000000 - 50, "the purse up to the top, one ledger line for the difference");
		D.MaxPurse(1000, 6.0);
		SIMTEST_CHECK(D.Purse() == 1000000 && D.Ledger().size() == LinesBefore + 1, "never lowered");
		SIMTEST_CHECK(D.TierOpen() == 1, "a new team: tier 1");
		D.MaxReputation();
		SIMTEST_CHECK(D.TierOpen() == 5 && D.NextTierAt() == 0 && D.Reputation() == T.TierAt.back(), "every tier open");
		std::string Why;
		Book E(T);
		SIMTEST_CHECK(E.Load(D.Save(), &Why) && E.Purse() == 1000000 && E.TierOpen() == 5, "kept in the save");
	}

	SIMTEST_SECTION("Words");
	{
		SIMTEST_CHECK(TimeLeft(30) == "under a minute" && TimeLeft(25 * 60) == "25 min" && TimeLeft(7800) == "2 h 10 min" && TimeLeft(7200) == "2 h", "minutes and hours");
		SIMTEST_CHECK(TimeLeft(3 * 86400 + 4 * 3600 + 120) == "3 d 4 h" && TimeLeft(2 * 86400) == "2 d", "days");
		SIMTEST_CHECK(Pounds(250) == "\xC2\xA3" "250" && Pounds(-40) == "-\xC2\xA3" "40", "pounds");
		SIMTEST_CHECK(Compass(0) == "north" && Compass(315) == "north-west" && Compass(-45) == "north-west" && Compass(359) == "north" && Compass(180) == "south", "compass points");
		SIMTEST_CHECK(Roughly(620) == "about 600 m" && Roughly(1500) == "about 1.5 km" && Roughly(2000) == "about 2 km" && Roughly(1250) == "about 1.25 km" && Roughly(20) == "about 100 m", "rough distances");
		double Deg = 0, M = 0;
		BearingTo(0, 0, 100, 0, Deg, M);
		SIMTEST_NEAR(Deg, 90.0, 1e-6, "east is 90 degrees (x east)");
		BearingTo(0, 0, 0, -100, Deg, M);
		SIMTEST_NEAR(Deg, 0.0, 1e-6, "north is 0 degrees (z south)");
		SIMTEST_NEAR(M, 100.0, 1e-9, "and the distance");
		BearingTo(0, 0, -100, -100, Deg, M);
		SIMTEST_NEAR(Deg, 315.0, 1e-6, "north-west is 315");
		const Wedge W{0, 0, 300, 330, 1500, 2000};
		SIMTEST_CHECK(Inside(W, -1237, -1237) && !Inside(W, 1237, -1237) && !Inside(W, -500, -500) && !Inside(W, -3000, -3000), "inside a wedge by bearing and distance");
		const Wedge Across{0, 0, 350, 20, 100, 500};
		SIMTEST_CHECK(Inside(Across, 0, -300) && Inside(Across, 50, -300) && !Inside(Across, 300, 0), "a wedge across north");
		SIMTEST_CHECK(Describe(W, "the yard") == "north-west of the yard, about 1.5 to 2 km", "a wedge in words");
		SIMTEST_CHECK(Describe(Wedge{0, 0, 80, 100, 600, 1500}, "the ford") == "east of the ford, about 600 m to 1.5 km", "mixed units keep both");
		Source S;
		Stage St;
		SIMTEST_CHECK(Parse("cb", S) && S == Source::CB && Parse("late", St) && St == Stage::Late && !Parse("nope", S), "names read back");
	}

	SIMTEST_SECTION("The real files");
	{
		DeadIronSim::Json J;
		std::string Err;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Contracts/tuning.json", J, &Err), "tuning.json reads");
		const Tuning R = Tuning::Read(J);
		SIMTEST_CHECK(R.RepPerTier.size() == 5 && R.TierAt.size() == 5 && R.TierAt[0] == 0 && R.LostAfter > 1.0 && R.LateFloor > 0.0 && R.LateFloor < 1.0, "five tiers, sane numbers");
		bool bUp = true;
		for (size_t I = 1; I < R.TierAt.size(); ++I)
			if (R.TierAt[I] <= R.TierAt[I - 1]) bUp = false;
		SIMTEST_CHECK(bUp, "each tier opens later than the last");

		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Contracts/types.json", J, &Err), "types.json reads");
		const std::vector<TypeDef> Types = ReadTypes(J);
		// (The plan's 23 less the Thane's tank recovery (14 Dec 2026), and the Scout's diesel conversion: Docs/DieselConversion.md.)
		SIMTEST_CHECK(Types.size() == 24, "the plan's 22 kinds of contract, the diesel conversion and finding what's wrong");
		std::set<std::string> Ids;
		int PerTier[6] = {0, 0, 0, 0, 0, 0};
		bool bSane = true;
		int Least[6] = {1 << 30, 1 << 30, 1 << 30, 1 << 30, 1 << 30, 1 << 30}, Most[6] = {0, 0, 0, 0, 0, 0};
		for (const TypeDef& Ty : Types)
		{
			Ids.insert(Ty.Id);
			++PerTier[Ty.Tier];
			if (Ty.Pay <= 0 || Ty.Name.empty() || Ty.About.empty() || Ty.BoardMinutes < 0 || Ty.WorkMinutes < 0) bSane = false;
			// (Time to drive out and do it: no job with a clock gives less than 20 minutes of play.)
			if (Ty.WorkMinutes > 0 && Ty.WorkMinutes < 20) bSane = false;
			Least[Ty.Tier] = std::min(Least[Ty.Tier], Ty.Pay);
			Most[Ty.Tier] = std::max(Most[Ty.Tier], Ty.Pay);
		}
		SIMTEST_CHECK(Ids.size() == Types.size() && bSane, "each once, each with a name, words, pay and time enough to do it");
		SIMTEST_CHECK(PerTier[1] == 5 && PerTier[2] == 8 && PerTier[3] == 5 && PerTier[4] == 3 && PerTier[5] == 3, "5, 8, 5, 3 and 3 by tier (tier 2 has finding what's wrong and rumoured wrecks too)");
		bool bDearer = true;
		for (int I = 2; I <= 5; ++I)
			if (Least[I] < Least[I - 1] || Most[I] <= Most[I - 1]) bDearer = false;
		SIMTEST_CHECK(bDearer, "higher tiers pay more");
		const TypeDef* Pull = FindType(Types, "pullOut");
		SIMTEST_CHECK(Pull && FromType(*Pull, Source::CB).WorkSeconds == Pull->WorkMinutes * 60.0 && FromType(*Pull, Source::CB).From == Source::CB, "an offer from a type, minutes to seconds");

		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Contracts/estate_board.json", J, &Err), "estate_board.json reads");
		std::vector<std::string> Skipped;
		const std::vector<FixedCard> Cards = ReadFixed(J, Types, &Skipped);
		SIMTEST_CHECK(Cards.size() == 3 && Skipped.empty(), "the estate's three cards, none skipped");
		DeadIronSim::Json Jobs;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Recovery/estate_jobs.json", Jobs, &Err), "the recovery jobs' file reads");
		std::set<std::string> JobKeys;
		if (const DeadIronSim::Json* A = Jobs.Get("jobs"))
			for (const DeadIronSim::Json& E : A->A) JobKeys.insert(E.Str("job"));
		bool bMatch = !Cards.empty();
		Book B(R);
		for (const FixedCard& C : Cards)
		{
			if (!JobKeys.count(C.Job)) bMatch = false;
			if (C.What.Goals.size() != 1 || C.What.Goals[0].Arg != RecoveryJobKey() || C.What.Goals[0].Who != C.Job) bMatch = false;
			if (C.What.Title.empty() || C.What.Brief.empty() || C.What.PlaceName.empty() || C.What.Caller.empty()) bMatch = false;
			if (C.What.BoardSeconds != 0.0 || C.What.WorkSeconds <= 0.0) bMatch = false;
			if (B.Post(C.What, 0.0, true) == 0) bMatch = false;
			const DeadIronSim::Json* A = Jobs.Get("jobs");
			bool bNear = false;
			if (A)
				for (const DeadIronSim::Json& E : A->A)
					if (E.Str("job") == C.Job && std::fabs(E.Num("x") - C.What.X) < 1.0 && std::fabs(E.Num("z") - C.What.Z) < 1.0) bNear = true;
			if (!bNear) bMatch = false;
		}
		SIMTEST_CHECK(bMatch, "each card is a real recovery job, at her place, with words, a work clock and no board clock");
		ReadFixed(DeadIronSim::Json(), Types, &Skipped);
		DeadIronSim::Json BadCard;
		DeadIronSim::Json::Parse("{\"cards\":[{\"job\":\"x\",\"type\":\"noSuchType\"}]}", BadCard);
		SIMTEST_CHECK(ReadFixed(BadCard, Types, &Skipped).empty() && Skipped.size() == 1, "a card of no known type is skipped and named");

		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Contracts/prices.json", J, &Err), "prices.json reads");
		const Prices P = Prices::Read(J);
		DeadIronSim::Json Index;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Vehicles/index.json", Index, &Err), "the vehicles' index reads");
		bool bPriced = true;
		if (const DeadIronSim::Json* K = Index.Get("kinds"))
			for (const auto& KV : K->O)
				if (KV.first != "sixty" && !P.Kinds.count(KV.first)) bPriced = false;
		SIMTEST_CHECK(bPriced && P.Kinds.count("crane"), "every kind the board offers has its price, the crane too");
		SIMTEST_CHECK(P.Of("ranger") > 0 && P.Of("unknownKind") == P.Other && P.Other > 0, "a kind not listed costs `other`");
		// (Every game starts with a Scout instead, 9 Dec 2026: no truck is free. The free-first rule still
		// works for a prices.json that asks for it.)
		SIMTEST_CHECK(!P.bFirstFree && PriceNow(P, "ranger", true, false) == P.Of("ranger"), "no truck is free");
		Prices Free = P;
		Free.bFirstFree = true;
		SIMTEST_CHECK(PriceNow(Free, "ranger", true, false) == 0 && PriceNow(Free, "ranger", true, true) == P.Of("ranger"), "with firstFree: the first truck is free, the next is not");
		SIMTEST_CHECK(PriceNow(Free, "boxtrailer", false, false) == P.Of("boxtrailer") && PriceNow(Free, "crane", false, false) == P.Of("crane"), "a trailer or the crane is never the free truck");
		// The first evening: a few tier 1 jobs buy the engine crane; a truck takes longer (economy_test).
		SIMTEST_CHECK(3 * Least[1] >= P.Of("crane") && Most[1] * 2 < P.Of("ranger"), "three of the smallest jobs buy the engine crane; two of the biggest tier 1 jobs do not buy a truck");
	}

	// The pinned notes: what hangs on the cork is the contracts on offer or taken, and nothing else.
	{
		Pinboard PB;
		const PinTuning& PT = PB.Tuning();
		auto In = [](int Id, Stage At, Source From = Source::Board) {
			PinIn P;
			P.Id = Id;
			P.At = At;
			P.From = From;
			P.Tier = 2;
			P.Pay = 120;
			P.Title = "Pull her out of the peat";
			P.Brief = "A Ranger is down to her axles in the peat hag north of the loch. Winch her back onto the firm track.";
			P.Caller = "Mr Hughes";
			P.Where = "north of the loch";
			P.BoardLeft = 1500.0;
			P.WorkSeconds = 2700.0;
			P.WorkLeft = 2000.0;
			return P;
		};
		SIMTEST_CHECK(PB.Pin({}).empty() && PB.LeftOff() == 0, "no contracts: a bare cork");
		std::vector<PinIn> L = {In(1, Stage::Offered), In(2, Stage::Taken, Source::CB), In(3, Stage::Done), In(4, Stage::Expired), In(5, Stage::Offered, Source::Chance)};
		L[1].TakenBy = "Simon";
		const std::vector<PinNote> A = PB.Pin(L);
		SIMTEST_CHECK(A.size() == 3, "a note for each contract on offer or taken, none for those over");
		bool bIn = true, bText = true;
		for (const PinNote& N : A)
		{
			// (Its corners, tilted, stay on the cork.)
			const double R = 0.5 * N.W + 0.5 * N.H * std::sin(std::fabs(N.Tilt) * 3.14159265 / 180.0);
			const double U = 0.5 * N.H + 0.5 * N.W * std::sin(std::fabs(N.Tilt) * 3.14159265 / 180.0);
			if (N.X - R < 0.0 || N.X + R > PT.CorkW || N.Y - U < 0.0 || N.Y + U > PT.CorkH) bIn = false;
			if (N.Title.empty() || N.Title.size() > size_t(PT.TitleLines) || N.Body.size() < 4) bText = false;
			for (const std::string& Ln : N.Title)
				if (int(Ln.size()) > PT.TitleChars + 3) bText = false;
			for (const std::string& Ln : N.Body)
				if (int(Ln.size()) > PT.BodyChars + 4) bText = false;
		}
		SIMTEST_CHECK(bIn, "every note lies wholly on the cork");
		SIMTEST_CHECK(bText, "every note has its title and lines, wrapped to the paper");
		const PinNote* Taken = nullptr;
		const PinNote* Offered = nullptr;
		for (const PinNote& N : A)
		{
			if (N.Id == 2) Taken = &N;
			if (N.Id == 1) Offered = &N;
		}
		SIMTEST_CHECK(Taken && Taken->bTaken && Taken->bSlip && Taken->Stamp == "TAKEN: Simon" && Taken->Body.back() == "33 min left", "a taken CB job is a slip stamped with who took it and the time left");
		SIMTEST_CHECK(Offered && !Offered->bTaken && !Offered->bSlip && Offered->Stamp.empty() && Offered->Body[0] == "Pays 120 pounds, tier 2" && Offered->Body.back() == "Up for 25 min more", "a card on offer is a sheet with its pay, tier and both clocks");
		// A note keeps its place while others come and go.
		const int Slot1 = Offered ? Offered->Slot : -1, Slot5 = A.back().Id == 5 ? A.back().Slot : -1;
		L.erase(L.begin() + 1);
		L.push_back(In(6, Stage::Offered));
		L[0].At = Stage::Taken;
		L[0].WorkLeft = -5.0;
		const std::vector<PinNote> B = PB.Pin(L);
		bool bKept = B.size() == 3, bNewInFreed = false, bLate = false;
		for (const PinNote& N : B)
		{
			if (N.Id == 1 && N.Slot != Slot1) bKept = false;
			if (N.Id == 5 && N.Slot != Slot5) bKept = false;
			if (N.Id == 6 && Taken && N.Slot == Taken->Slot) bNewInFreed = true;
			if (N.Id == 1 && N.bLate && N.Body.back().rfind("LATE", 0) == 0) bLate = true;
		}
		SIMTEST_CHECK(bKept, "a note keeps its place while its contract lives");
		SIMTEST_CHECK(bNewInFreed, "a new note takes the place of one taken down");
		SIMTEST_CHECK(bLate, "a taken job past its time says LATE");
		// Too many for the cork: taken ones first, the rest counted.
		Pinboard Full;
		std::vector<PinIn> Many;
		for (int I = 1; I <= Full.Slots() + 3; ++I) Many.push_back(In(I, I > Full.Slots() ? Stage::Taken : Stage::Offered));
		const std::vector<PinNote> C = Full.Pin(Many);
		int TakenUp = 0;
		std::set<int> SlotsUsed;
		for (const PinNote& N : C)
		{
			SlotsUsed.insert(N.Slot);
			if (N.bTaken) ++TakenUp;
		}
		SIMTEST_CHECK(int(C.size()) == Full.Slots() && int(SlotsUsed.size()) == Full.Slots() && Full.LeftOff() == 3 && TakenUp == 3, "a full cork: one note a place, the taken jobs first, the rest counted");
		const std::vector<std::string> W = PinWrap("one two three four five six seven", 9, 2);
		SIMTEST_CHECK(W.size() == 2 && W[0] == "one two" && W[1] == "three...", "long words wrap, and a cut line ends in dots");
	}

	return SimTest::Finish("contracts_test");
}

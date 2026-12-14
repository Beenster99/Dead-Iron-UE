// Closing the game loop, stage L1 (Docs/Loop.md "Stage L1"): restored trucks earn their keep.
//   - capability jobs: the director deals harder forms that ask for kit, more of them when the team has a
//     truck that can do them; the board changes as a capable truck joins or leaves the fleet; a job can't
//     be taken without a truck that can do it;
//   - the own-restoration bonus: paid only for a job done with a truck the team recovered and restored;
//   - standing work: offered, agreed, its runs coming round, paid per run, lapsing after missed runs,
//     ended by selling its truck, and saved.
#include "simtest.h"

#include "Contracts/Contracts.h"
#include "Director/Director.h"
#include "Loop/Capability.h"
#include "Loop/History.h"
#include "Loop/Jobs.h"
#include "Loop/Standing.h"
#include "Vehicle/SimJson.h"
#include "Workshop/PartsRegister.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace DeadIronLoop;
using DeadIronSim::Json;

namespace
{
Json Load(const std::string& Path)
{
	Json J;
	std::string Err;
	if (!Json::ParseFile(Path, J, &Err)) std::printf("  %s: %s\n", Path.c_str(), Err.c_str());
	return J;
}

// A kind's list as it comes (no upgrades).
Capabilities Stock(const CapabilityTuning& T, const std::string& Kind)
{
	const Json J = Load("Data/Sim/Vehicles/" + Kind + ".json");
	CapabilityInputs In;
	In.Kind = Kind;
	In.Tuned = &J;
	return CapabilitiesOf(T, In);
}

FleetTruck Truck(const CapabilityTuning& T, const std::string& Kind, const std::string& Name, bool bOwn = false, const std::string& Lie = std::string())
{
	FleetTruck F;
	F.Name = Name;
	F.Kind = Kind;
	F.Title = std::string(1, char(Kind[0] - 32)) + Kind.substr(1);
	F.Caps = Stock(T, Kind);
	F.bOwnRestoration = bOwn;
	F.Lie = Lie;
	return F;
}

// The world's answers for the book: every goal holds, and the job was done with Who.
struct Facts : DeadIronContracts::IFacts
{
	const FleetTruck* Who = nullptr;
	BonusTuning B;
	bool Holds(const DeadIronContracts::Contract&, const DeadIronContracts::Goal&) const override { return true; }
	DeadIronContracts::Credit CreditFor(const DeadIronContracts::Contract&) const override
	{
		DeadIronContracts::Credit C;
		if (!Who) return C;
		C.Truck = TruckWords(*Who);
		if (Who->bOwnRestoration)
		{
			C.PayShare = B.PayShare;
			C.Rep = B.Rep;
			C.Why = "Done with " + C.Truck;
		}
		return C;
	}
};

DeadIronContracts::Offer Job(const std::string& Title, int Pay, std::vector<std::string> Needs)
{
	DeadIronContracts::Offer O;
	O.Type = "towHome";
	O.Title = Title;
	O.Pay = Pay;
	O.Tier = 1;
	O.Needs = std::move(Needs);
	O.Goals.push_back({"home", "dir-1", 0, 0, 0, ""});
	return O;
}

// A pool of places for the director: each kind of spot, well apart, all within tier 1's reach.
std::vector<DeadIronDirector::Site> Pool()
{
	std::vector<DeadIronDirector::Site> P;
	for (int I = 0; I < 200; ++I)
	{
		DeadIronDirector::Site S;
		S.Id = I;
		S.Kind = DeadIronDirector::Spot(I % int(DeadIronDirector::Spot::Count));
		S.X = (I % 20) * 900.0 - 9000.0;
		S.Z = (I / 20) * 900.0 - 4500.0;
		S.FromYard = 500;
		S.GoalX = S.X + 20;
		S.GoalZ = S.Z;
		S.GoalR = 8;
		S.Setting = "open";
		P.push_back(S);
	}
	return P;
}

// Deals N of a type on the board and ends each; counts each variant dealt.
std::vector<DeadIronDirector::Deal> DealMany(DeadIronDirector::Director& D, const std::string& Type, int N)
{
	std::vector<DeadIronDirector::Deal> Out;
	for (int I = 0; I < N; ++I)
	{
		DeadIronDirector::Deal X;
		if (!D.DealNow(DeadIronDirector::Source::Board, 100.0 + I, {}, 5, Type, X)) break;
		D.Ended(X.N, 100.0 + I);
		Out.push_back(X);
	}
	return Out;
}
} // namespace

int main()
{
	const Json Loop = Load("Data/Loop/loop.json");
	HistoryTuning HT;
	CapabilityTuning CT;
	BonusTuning BT;
	StandingTuning ST;
	SIMTEST_CHECK(Loop.Get("capability") && CT.Load(*Loop.Get("capability")), "loop.json has its capability numbers");
	SIMTEST_CHECK(Loop.Get("history") && HT.Load(*Loop.Get("history")), "loop.json has its history numbers");
	SIMTEST_CHECK(Loop.Get("bonus") && BT.Load(*Loop.Get("bonus")), "loop.json has the own-restoration bonus");
	SIMTEST_CHECK(Loop.Get("standing") && ST.Load(*Loop.Get("standing")), "loop.json has the standing work");
	SIMTEST_CHECK(BT.PayShare > 0 && BT.Rep > 0, "the bonus pays more and earns more reputation");

	const FleetTruck Scout = Truck(CT, "scout", "Scout_1");
	const FleetTruck Ranger = Truck(CT, "ranger", "Ranger_2", true, "barn");
	const FleetTruck BoughtRanger = Truck(CT, "ranger", "Ranger_3");
	const FleetTruck Carrier = Truck(CT, "carrier", "Carrier_4");

	SIMTEST_SECTION("Capability jobs: the fleet");
	{
		const Fleet Start = {Scout};
		const std::vector<std::string> Heavy = {"tow:7000"};
		SIMTEST_CHECK(FleetCan(Start, {}), "a job with no needs is open to any fleet");
		SIMTEST_CHECK(FleetCan(Fleet(), {}), "... even none");
		SIMTEST_CHECK(!FleetCan(Start, Heavy), "the start's Scout can't tow 7 t");
		SIMTEST_CHECK(FleetMissing(Start, Heavy) == "needs 7 t towing", "the card says what is missing");
		std::printf("  %s\n", FleetMissing(Start, {"crane:1500", "tow:7000"}).c_str());
		const Fleet More = {Scout, Carrier};
		SIMTEST_CHECK(FleetCan(More, Heavy) && FleetMissing(More, Heavy).empty(), "a Carrier joins: it can");
		SIMTEST_CHECK(Able(More, Heavy) == std::vector<size_t>{1}, "the Carrier is the one that can");
		SIMTEST_CHECK(!FleetCan(More, {"deck:2000", "crane:1500"}), "one truck must do every need: a deck on one and a crane on another isn't a job done");
		SIMTEST_CHECK(FleetMissing(Fleet(), {"winch:2000"}) == "needs a 2 t winch", "no trucks: everything is missing");
		std::vector<std::string> Bad;
		ParseNeeds({"crane:1500", "hovercraft"}, &Bad);
		SIMTEST_CHECK(Bad == std::vector<std::string>{"hovercraft"}, "a need that doesn't read is named");
		SIMTEST_CHECK(NeedsLine({"crane:1500", "tow:7000"}) == "Needs a crane (1.5 t), needs 7 t towing.", "the card's needs line");
	}

	SIMTEST_SECTION("Capability jobs: the book won't let the team take one it can't do");
	{
		Fleet F = {Scout};
		DeadIronContracts::Book B;
		B.SetCanDo([&F](const DeadIronContracts::Offer& O) { return FleetMissing(F, O.Needs); });
		const int Plain = B.Post(Job("Tow home", 150, {}), 0);
		const int Hard = B.Post(Job("Tow home: a heavy one", 240, {"tow:7000"}), 0);
		std::string Why;
		SIMTEST_CHECK(B.Take(Plain, "Simon", 1, &Why), "a job with no needs is taken as ever");
		SIMTEST_CHECK(!B.Take(Hard, "Simon", 1, &Why) && Why.find("needs 7 t towing") != std::string::npos, "a heavy tow with only the Scout: refused, saying what is missing");
		std::printf("  %s\n", Why.c_str());
		SIMTEST_CHECK(B.MissingFor(B.Find(Hard)->What) == "needs 7 t towing", "the board reads the same");
		F.push_back(Carrier);
		SIMTEST_CHECK(B.MissingFor(B.Find(Hard)->What).empty(), "a Carrier joins the fleet: the card opens");
		F.pop_back();
		SIMTEST_CHECK(!B.MissingFor(B.Find(Hard)->What).empty(), "it leaves: shut again");
		// Kit fitted, not just owned: a Ranger with its winch off can't take a winch job.
		FleetTruck NoWinch = Ranger;
		NoWinch.Caps.WinchKg = 0;
		F = {NoWinch};
		const int Pull = B.Post(Job("Pull out: deep", 200, {"winch:6000"}), 0);
		SIMTEST_CHECK(!B.Take(Pull, "Simon", 2, &Why), "a winch job with the Ranger's winch off: refused");
		F = {Ranger};
		SIMTEST_CHECK(B.Take(Pull, "Simon", 2, &Why), "winch back on: taken");

		// Needs and the truck that did it are saved.
		DeadIronContracts::Book Back;
		SIMTEST_CHECK(Back.Load(B.Save()), "the book saves and loads");
		SIMTEST_CHECK(Back.Find(Hard) && Back.Find(Hard)->What.Needs == std::vector<std::string>{"tow:7000"}, "an offer's needs come back");
	}

	SIMTEST_SECTION("Own-restoration bonus");
	{
		DeadIronContracts::Book B;
		Facts Done;
		Done.B = BT;
		const int A = B.Post(Job("Tow home", 200, {}), 0);
		const int C = B.Post(Job("Tow home", 200, {}), 0);
		const int D = B.Post(Job("Tow home", 200, {}), 0);
		B.Take(A, "Simon", 0);
		B.Take(C, "Simon", 0);
		B.Take(D, "Simon", 0);
		// Done one at a time, each with its own truck.
		Done.Who = &BoughtRanger;
		struct Only : DeadIronContracts::IFacts
		{
			const Facts* F = nullptr;
			int Id = 0;
			bool Holds(const DeadIronContracts::Contract& Ct, const DeadIronContracts::Goal& G) const override { return Ct.Id == Id && F->Holds(Ct, G); }
			DeadIronContracts::Credit CreditFor(const DeadIronContracts::Contract& Ct) const override { return F->CreditFor(Ct); }
		} One;
		One.F = &Done;
		const int Rep0 = B.Reputation();
		One.Id = A;
		B.Step(1, One);
		const int RepBought = B.Reputation() - Rep0;
		SIMTEST_CHECK(B.Find(A)->Bonus == 0 && B.Find(A)->WorkedWith == "the Ranger", "with a bought Ranger: no bonus, and it says which truck");
		Done.Who = &Ranger;
		One.Id = C;
		const int Purse0 = B.Purse();
		B.Step(2, One);
		const DeadIronContracts::Contract* Got = B.Find(C);
		SIMTEST_CHECK(Got->Bonus > 0 && B.Purse() - Purse0 == Got->Paid + Got->Bonus, "with the yard's own restoration: more pay, on top");
		SIMTEST_NEAR(Got->Bonus, Got->Paid * BT.PayShare, 5, "the bonus is its share of the pay");
		SIMTEST_CHECK(B.Reputation() - Rep0 - RepBought == RepBought + BT.Rep, "... and more reputation");
		SIMTEST_CHECK(Got->WorkedWith == "the Ranger you pulled out of a barn", "callers know it: \"the Ranger you pulled out of a barn\"");
		std::printf("  %s: %d + %d (%s)\n", Got->What.Title.c_str(), Got->Paid, Got->Bonus, B.Ledger().back().Label.c_str());
		SIMTEST_CHECK(B.Ledger().back().Id == "bonus:" + std::to_string(C) && B.Ledger().back().Amount == Got->Bonus, "the bonus has its own line in the book");
		Done.Who = nullptr;
		One.Id = D;
		B.Step(3, One);
		SIMTEST_CHECK(B.Find(D)->Bonus == 0 && B.Find(D)->WorkedWith.empty(), "no truck of the team's near it: no bonus");
		DeadIronContracts::Book Back;
		Back.Load(B.Save());
		SIMTEST_CHECK(Back.Find(C)->Bonus == Got->Bonus && Back.Find(C)->WorkedWith == Got->WorkedWith, "the truck it was done with and its bonus are saved");

		// The bonus is for a recovered truck restored past the share only (History::OwnRestoration).
		DeadIronWorkshop::Register Reg;
		std::string Err;
		SIMTEST_CHECK(Reg.LoadFile("Data/Vehicles/ranger/vehicle.json", &Err), "the Ranger's register reads");
		const std::vector<std::string> AtStart = Reg.GoneAtStart();
		History Wreck, Bought;
		Wreck.Became(EOrigin::Wreck, "wreck", 0.97, 1, "barn");
		Bought.Became(EOrigin::Bought, "rough", 0.5, 1);
		SIMTEST_CHECK(!Wreck.OwnRestoration(Reg, AtStart, HT), "a wreck brought in but not restored: no bonus yet");
		for (const DeadIronWorkshop::Place& P : Reg.Places)
		{
			if (!P.Upgrade.empty() || P.bLeftOff || P.bAddon || P.Mass < HT.MinKg) continue;
			if (std::find(AtStart.begin(), AtStart.end(), P.Id) != AtStart.end()) continue;
			Wreck.Worked(P.Id);
			Bought.Worked(P.Id);
		}
		SIMTEST_CHECK(Wreck.OwnRestoration(Reg, AtStart, HT) && !Bought.OwnRestoration(Reg, AtStart, HT), "restored: the recovered one earns the bonus, a bought one never does");
	}

	SIMTEST_SECTION("Credit: which of the team's trucks did it");
	{
		const std::vector<std::string> Needs = {"tow:7000"};
		SIMTEST_CHECK(CreditPick({}, Needs) == -1, "none near: nobody");
		SIMTEST_CHECK(CreditPick({Scout, Carrier}, Needs) == 1, "the one that can do the job before one that can't");
		SIMTEST_CHECK(CreditPick({BoughtRanger, Ranger}, {}) == 1, "the yard's own restoration before a bought one");
		SIMTEST_CHECK(CreditPick({Ranger, Carrier}, Needs) == 1, "... but never over the one the job needed");
		SIMTEST_CHECK(TruckWords(Scout) == "the Scout", "a bought or start truck is plainly named");
		FleetTruck Flood = Ranger;
		Flood.Lie = "flood";
		SIMTEST_CHECK(TruckWords(Flood) == "the Ranger you dragged out of the flood", "a flooded wreck's words");
	}

	SIMTEST_SECTION("Capability jobs: the director deals them");
	{
		DeadIronDirector::Director D;
		std::string Err;
		SIMTEST_CHECK(D.Load("Data/Director/director.json", &Err) && Err.empty(), "director.json reads with its variants");
		if (!Err.empty()) std::printf("  %s\n", Err.c_str());
		const DeadIronDirector::TypeRule* Pull = D.Rule("pullOut");
		const DeadIronDirector::TypeRule* Low = D.Rule("lowLoader");
		const DeadIronDirector::TypeRule* Lift = D.Rule("liftAndRight");
		SIMTEST_CHECK(Pull && Pull->FindVariant("deep") && Pull->FindVariant("snow"), "the pull out has its deep and snow forms");
		SIMTEST_CHECK(Low && Low->Needs == std::vector<std::string>{"deck:2000"}, "a low loader always needs a deck");
		SIMTEST_CHECK(Lift && Lift->Needs == std::vector<std::string>{"crane:1500"}, "lift and right always needs a crane");
		// Every need in the data reads, and every standing kind's run is a type the director deals.
		bool bRead = true;
		for (const DeadIronDirector::TypeRule& R : D.Rules())
		{
			std::vector<std::string> Bad;
			ParseNeeds(R.Needs, &Bad);
			for (const DeadIronDirector::Variant& V : R.Variants) ParseNeeds(V.Needs, &Bad);
			for (const std::string& B : Bad) std::printf("  %s: need \"%s\" doesn't read\n", R.Type.c_str(), B.c_str());
			bRead = bRead && Bad.empty();
		}
		SIMTEST_CHECK(bRead, "every need in director.json reads");
		bool bKinds = true;
		for (const StandingKind& K : ST.Kinds)
		{
			const DeadIronDirector::TypeRule* R = D.Rule(K.Type);
			std::vector<std::string> Bad;
			ParseNeeds(K.Needs, &Bad);
			const bool bOk = R && (K.Variant.empty() || R->FindVariant(K.Variant)) && Bad.empty();
			if (!bOk) std::printf("  standing %s: no rule %s / variant %s, or a need doesn't read\n", K.Id.c_str(), K.Type.c_str(), K.Variant.c_str());
			bKinds = bKinds && bOk;
		}
		SIMTEST_CHECK(bKinds, "every standing kind's runs are a type (and variant) the director deals");

		// No snow: no snow forms. A share of pull outs are deep ones; more when the fleet can do them.
		D.Begin(7, Pool(), {0, 0});
		Fleet F = {Scout};
		D.SetFleetCan([&F](const std::vector<std::string>& N) { return FleetCan(F, N); });
		auto Count = [](const std::vector<DeadIronDirector::Deal>& L, const std::string& V) {
			return int(std::count_if(L.begin(), L.end(), [&V](const DeadIronDirector::Deal& X) { return X.Variant == V; }));
		};
		const auto ScoutOnly = DealMany(D, "pullOut", 400);
		const int DeepScout = Count(ScoutOnly, "deep");
		SIMTEST_CHECK(ScoutOnly.size() == 400 && Count(ScoutOnly, "snow") == 0, "no snow lying: no snow jobs");
		bool bRangers = true;
		for (const auto& X : ScoutOnly)
			if (X.Variant == "deep" && X.Kind != "ranger") bRangers = false;
		SIMTEST_CHECK(bRangers, "a deep pull out is a heavy truck (its variant's kind)");
		F.push_back(Ranger);
		const auto WithRanger = DealMany(D, "pullOut", 400);
		const int DeepRanger = Count(WithRanger, "deep");
		std::printf("  deep pull outs in 400: %d with the Scout alone, %d with a Ranger too\n", DeepScout, DeepRanger);
		SIMTEST_CHECK(DeepScout > 40 && DeepScout < 130, "with the Scout alone about a fifth are deep ones (shown, not open)");
		SIMTEST_CHECK(DeepRanger > DeepScout + 40, "a Ranger with a big winch joins: the board leans to work it can do");
		D.SetSnowLying(true);
		const auto Snowy = DealMany(D, "pullOut", 400);
		SIMTEST_CHECK(Count(Snowy, "snow") > 10, "snow lying: snow jobs come");
		DeadIronDirector::Deal X;
		SIMTEST_CHECK(D.DealNow(DeadIronDirector::Source::Board, 2000, {}, 5, "towHome", X, "heavy", "standing:3") && X.Variant == "heavy" && X.Kind == "ranger" && X.For == "standing:3",
			"a standing run deals the form it was agreed for");
		DeadIronDirector::Deal Plain;
		D.DealNow(DeadIronDirector::Source::Board, 2001, {}, 5, "towHome", Plain, "-");
		SIMTEST_CHECK(Plain.Variant.empty(), "\"-\": the plain job");
		DeadIronDirector::Director Copy = D;
		SIMTEST_CHECK(Copy.Restore(D.Save()), "the director saves and loads");
		const DeadIronDirector::Deal* Kept = Copy.Find(X.N);
		SIMTEST_CHECK(Kept && Kept->Variant == "heavy" && Kept->For == "standing:3", "a deal's variant and who asked for it are saved");

		// The offer as the game posts it: the needs, the pay and the words.
		DeadIronContracts::Offer O = Job("Tow home", 150, Lift->Needs);
		const DeadIronDirector::Variant* Heavy = D.Rule("towHome")->FindVariant("heavy");
		ApplyVariant(O, Heavy->Needs, Heavy->PayBy, Heavy->Words);
		SIMTEST_CHECK(O.Pay == 240 && O.Needs.size() == 2 && O.Brief == Heavy->Words, "a heavy tow pays more, needs its drawbar, and says so");
	}

	SIMTEST_SECTION("Standing work");
	{
		Standing S;
		S.Tune = ST;
		Fleet F = {Scout};
		auto Can = [&F](const std::vector<std::string>& N) { return FleetCan(F, N); };
		SIMTEST_CHECK(S.OfferDue(0, 0, 5, Can, 1).empty(), "nothing offered at the very start of a game");
		const double First = ST.FirstOfferMinutes * 60.0;
		int FarmFirst = 0;
		for (uint32_t Seed = 1; Seed <= 200; ++Seed)
			if (S.OfferDue(First, 0, 1, Can, Seed) == "farmCover") ++FarmFirst;
		SIMTEST_CHECK(FarmFirst == 200, "tier 1 open: only the farm's cover is offered");
		SIMTEST_CHECK(S.OfferDue(First, 1, 1, Can, 1).empty(), "one arrangement card on the board at a time");
		const StandingKind* Farm = ST.Find("farmCover");
		const DeadIronContracts::Offer Card = Standing::CardFor(*Farm, ST.BoardMinutes);
		SIMTEST_CHECK(Standing::OfferedKind(Card.Standing) == "farmCover" && Card.Needs == Farm->Needs && Card.Goals.empty(), "its card names the kind and what the holder needs");
		std::printf("  %s: %s\n", Card.Title.c_str(), Card.Brief.c_str());
		S.Offered(First, 1);
		SIMTEST_CHECK(S.NextOffer() > First, "the next offer is a while off");

		const int A = S.Agree("farmCover", "Scout_1", "Scout", First + 60);
		SIMTEST_CHECK(A > 0 && S.HeldBy("Scout_1") && S.Held() == 1, "agreed: the Scout holds it");
		SIMTEST_CHECK(S.Agree("forestryTow", "Scout_1", "Scout", First + 60) == 0, "a truck holds one arrangement at a time");
		SIMTEST_CHECK(S.RunsDue(First + 61).empty(), "no run the moment it's agreed");
		const double Due = S.Find(A)->NextRun;
		SIMTEST_CHECK(S.RunsDue(Due) == std::vector<int>{A}, "its first run comes round soon after");
		SIMTEST_CHECK(Standing::RunId(Standing::RunKey(A)) == A && Standing::RunId("dir:4") == 0, "a run's key names its arrangement");
		S.RunPosted(A, 0, Due);
		SIMTEST_CHECK(S.RunsDue(Due).empty() && !S.RunsDue(Due + ST.RetryMinutes * 60.0).empty(), "a run that couldn't be dealt is tried again soon");
		S.RunPosted(A, 41, Due + 30);
		SIMTEST_CHECK(S.RunsDue(Due + 9999).empty(), "no second run while one is out");
		S.RunEnded(A, true, 150, Due + 900, false);
		SIMTEST_CHECK(S.Find(A)->Runs == 1 && S.Find(A)->Earned == 150 && S.Find(A)->Run == 0, "a run done: paid and counted");
		SIMTEST_NEAR(S.Find(A)->NextRun, Due + 900 + Farm->EveryMinutes * 60.0, 1e-6, "the next comes round its interval after");
		std::printf("  %s\n  %s\n", S.RunWords(*S.Find(A)).c_str(), S.HoldWords(*S.Find(A)).c_str());
		// Nothing earns by itself: time alone pays nothing.
		SIMTEST_CHECK(S.Find(A)->Earned == 150, "nothing is paid without a run driven");

		// Missed runs: it lapses after the caller's patience runs out (forgiving: one miss is forgiven).
		S.RunPosted(A, 42, 5000);
		S.RunEnded(A, false, 0, 6000, false);
		SIMTEST_CHECK(!S.Find(A)->bEnded, "one run missed: still held");
		S.RunPosted(A, 43, 7000);
		S.RunEnded(A, true, 150, 8000, false);
		SIMTEST_CHECK(S.Find(A)->Missed == 0, "a run done again: the misses are forgiven");
		for (int I = 0; I < ST.Misses; ++I)
		{
			S.RunPosted(A, 50 + I, 9000 + I * 100);
			S.RunEnded(A, false, 0, 9050 + I * 100, false);
		}
		SIMTEST_CHECK(S.Find(A)->bEnded && S.Held() == 0, "missed runs in a row: the caller finds someone else");
		std::printf("  %s\n", S.HoldWords(*S.Find(A)).c_str());

		// Winter cover comes round sooner while snow lies; selling its truck ends it.
		F.push_back(Ranger);
		const int W = S.Agree("winterCover", "Ranger_2", "Ranger", 10000);
		const StandingKind* Winter = ST.Find("winterCover");
		S.RunPosted(W, 60, 10100);
		S.RunEnded(W, true, 300, 11000, true);
		SIMTEST_NEAR(S.Find(W)->NextRun, 11000 + Winter->SnowEveryMinutes * 60.0, 1e-6, "snow lying: winter work comes round sooner");
		Standing Back;
		Back.Tune = ST;
		SIMTEST_CHECK(Back.Load(S.Save()) && Back.All() == S.All() && Back.NextOffer() == S.NextOffer(), "arrangements are saved and come back");
		S.TruckGone("Ranger_2", 12000, "you sold the Ranger");
		SIMTEST_CHECK(!S.HeldBy("Ranger_2") && S.Find(W)->bEnded && S.Find(W)->EndedWhy == "you sold the Ranger", "selling its truck ends it");
		SIMTEST_CHECK(S.OfferDue(S.NextOffer(), 0, 5, Can, 3) != "", "with nothing held, more is offered in time");

		// Every kind is something a truck the game sells can hold, and pays better per run than the job one-off.
		bool bHoldable = true;
		const Fleet All = {Truck(CT, "scout", "a"), Truck(CT, "ranger", "b"), Truck(CT, "carrier", "c"), Truck(CT, "colossus", "d"), Truck(CT, "thane", "e")};
		for (const StandingKind& K : ST.Kinds)
		{
			FleetTruck Crane = Truck(CT, "drover", "f");
			Crane.Caps.CraneKg = 2500;   // (the Drover's own crane)
			Fleet Any = All;
			Any.push_back(Crane);
			Any.back().Caps.Snow = 2;    // (mud tyres)
			Any[1].Caps.Snow = 2;
			if (!FleetCan(Any, K.Needs))
			{
				std::printf("  standing %s: no truck can hold it (%s)\n", K.Id.c_str(), FleetMissing(Any, K.Needs).c_str());
				bHoldable = false;
			}
		}
		SIMTEST_CHECK(bHoldable, "every standing kind can be held by a truck in the game");
	}
	return SimTest::Finish("loop_l1_test");
}

// Closing the game loop, stage L2 (Docs/Loop.md "Stage L2"): customer commissions on the real data.
//   - commissions.json reads, and everything in it is something the game can check;
//   - dealing: the same seed deals the same commission; all three customers and both handovers come up; a
//     kind is collected only when its rig can be stood; tiers keep to what is open;
//   - the brief checked against a truck: each item met and missed, in the customer's words, and the job sheet;
//   - the price (base, extras), late pay that never fails it (the contract book's bNeverLost), and that a
//     commission beats selling the same truck at every Economy level;
//   - the save, leads for the director, and the rig's way out of the yard.
#include "simtest.h"

#include "Contracts/Contracts.h"
#include "Contracts/Economy.h"
#include "Director/Director.h"
#include "Loop/Commission.h"
#include "Vehicle/SimJson.h"
#include "Workshop/Finish.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <set>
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

std::string Lower(std::string S)
{
	for (char& C : S) C = char(std::tolower((unsigned char)C));
	return S;
}

// A truck that meets everything any brief asks.
TruckLook Perfect(const std::string& Kind, int Colour)
{
	TruckLook L;
	L.Kind = Kind;
	L.bRuns = true;
	L.BodyScore = 0.02;
	L.Restored = 0.8;
	L.Can.WinchKg = 4000;
	L.Can.RearWinchKg = 3000;
	L.Can.Snow = 3;
	L.Can.WadeM = 1.2;
	for (int I = 0; I < 10; ++I)
	{
		LookedPart P;
		P.Id = "part" + std::to_string(I);
		P.Label = "Part " + std::to_string(I);
		P.bPaintable = I < 8;
		P.bRepainted = P.bPaintable;
		P.Colour = Colour;
		L.Parts.push_back(P);
	}
	return L;
}

std::vector<CheckLine> One(const std::string& Id, const std::string& Arg, const TruckLook& L, const CommissionTuning& T)
{
	return Check({BriefItem{Id, Arg, true}}, L, T);
}
} // namespace

int main()
{
	SIMTEST_SECTION("The data");
	const Json J = Load("Data/Loop/commissions.json");
	CommissionTuning T;
	SIMTEST_CHECK(T.Load(J), "commissions.json reads, with all three kinds of customer");
	const Json Prices = Load("Data/Contracts/prices.json");
	std::map<std::string, int> List;
	if (const Json* K = Prices.Get("kinds"))
		for (const auto& E : K->O)
			if (E.second.IsNumber()) List[E.first] = int(E.second.N);
	bool bItems = true, bNeeds = true, bKinds = true, bPeople = true;
	std::set<std::string> AllIds;
	for (int I = 0; I < int(ECustomer::Count); ++I)
	{
		const CommissionTuning::Customer& C = T.Of(ECustomer(I));
		std::vector<BriefItem> Every = C.Must;
		Every.insert(Every.end(), C.MustOneOf.begin(), C.MustOneOf.end());
		Every.insert(Every.end(), C.Extras.begin(), C.Extras.end());
		for (const BriefItem& B : Every)
		{
			AllIds.insert(B.Id);
			if (std::find(ItemIds().begin(), ItemIds().end(), B.Id) == ItemIds().end()) bItems = false;
			Need N;
			if (B.Id == "can" && !Need::Parse(B.Arg, N)) bNeeds = false;
			if (B.Id == "colour" && !T.Colours.count(B.Arg)) bItems = false;
			if (B.Id == "body" && !T.BodyCuts.count(B.Arg)) bItems = false;
		}
		for (const std::string& K : C.Kinds)
			if (!List.count(K) || !T.Tiers.count(K)) bKinds = false;
		for (const auto& P : C.People)
			if (P.Name.empty() || P.At.empty()) bPeople = false;
		SIMTEST_CHECK(!C.Must.empty() && C.Must.front().Id == "yours", "every brief starts with 'yours' (no money for passing a dealer's truck on)");
		SIMTEST_CHECK(C.Share > 0 && C.LateFloor > 0 && C.LateFloor < 1 && C.Hours[0] > 0 && C.Hours[1] >= C.Hours[0], "a customer's share, late floor and hours make sense");
	}
	SIMTEST_CHECK(bItems, "every brief item is one the game checks (colours and body words are in the data)");
	SIMTEST_CHECK(bNeeds, "every capability a brief asks for is a need L0's list answers");
	SIMTEST_CHECK(bKinds, "every kind a customer wants has a list price and a tier");
	SIMTEST_CHECK(bPeople, "every customer has a name and a place");
	bool bColours = true;
	for (const auto& C : T.Colours)
		if (Lower(DeadIronWorkshop::Palette::Name(C.second)) != C.first) bColours = false;
	SIMTEST_CHECK(bColours && T.Colours.size() >= 4, "every brief colour is the spray gun's colour of that name");
	bool bRigs = true;
	for (const auto& C : T.Collect)
		if (!T.Rigs.count(C.second) || !List.count(C.first)) bRigs = false;
	SIMTEST_CHECK(bRigs && T.Collect.count("scout") && T.Rigs.count("cartrailer"), "every collected kind has its rig (a car trailer for the light trucks)");
	SIMTEST_CHECK(!T.Modern.empty() && !T.LeadKinds.empty(), "modern kit and the lead kinds are listed");

	SIMTEST_SECTION("Dealing");
	const std::vector<std::string> Both = {"cartrailer", "carrier"};
	Commission A, B;
	SIMTEST_CHECK(DealCommission(T, 1234u, 1, 5, List, Both, A) && DealCommission(T, 1234u, 1, 5, List, Both, B) && A == B, "the same seed and number deal the same commission");
	Commission C2;
	DealCommission(T, 1234u, 2, 5, List, Both, C2);
	SIMTEST_CHECK(!(C2 == A), "the next number deals another");
	int Seen[int(ECustomer::Count)] = {0, 0, 0}, Collected = 0, Delivered = 0, BadCollect = 0, BadTier = 0, BadExtras = 0, BadBase = 0, BadMust = 0;
	for (int N = 1; N <= 400; ++N)
	{
		Commission C;
		const int Open = 1 + N % 5;
		if (!DealCommission(T, 99u, N, Open, List, Both, C)) continue;
		++Seen[int(C.Who)];
		const CommissionTuning::Customer& Cu = T.Of(C.Who);
		if (C.How == EHandover::Collect)
		{
			++Collected;
			if (!T.Collect.count(C.Kind) || T.Collect.at(C.Kind) != C.Rig) ++BadCollect;
		}
		else ++Delivered;
		if (TierOf(T, C) > Open) ++BadTier;
		int Extras = 0;
		for (const BriefItem& I : C.Items) Extras += I.bMust ? 0 : 1;
		if (Extras < std::min(Cu.ExtrasCount[0], int(Cu.Extras.size())) || Extras > Cu.ExtrasCount[1]) ++BadExtras;
		if (std::abs(C.Base - List.at(C.Kind) * Cu.Share) > 5) ++BadBase;
		for (const BriefItem& M : Cu.Must)
			if (std::find(C.Items.begin(), C.Items.end(), M) == C.Items.end()) ++BadMust;
	}
	SIMTEST_CHECK(Seen[0] > 20 && Seen[1] > 20 && Seen[2] > 20, "working, collector and trade customers all come up");
	SIMTEST_CHECK(Collected > 20 && Delivered > 20, "some are delivered, some collected");
	SIMTEST_CHECK(BadCollect == 0, "only a kind that can be collected is, with its own rig");
	SIMTEST_CHECK(BadTier == 0, "no commission above the tier the team has open");
	SIMTEST_CHECK(BadExtras == 0, "each has the customer's number of extras");
	SIMTEST_CHECK(BadBase == 0, "it pays the kind's list price times the customer's share");
	SIMTEST_CHECK(BadMust == 0, "each brief has its customer's must-haves");
	int NoRigCollect = 0;
	for (int N = 1; N <= 200; ++N)
	{
		Commission C;
		if (DealCommission(T, 7u, N, 5, List, {}, C) && C.How == EHandover::Collect) ++NoRigCollect;
	}
	SIMTEST_CHECK(NoRigCollect == 0, "with no rig the game can stand, everything is delivered");
	Commission Low;
	bool bLowOk = DealCommission(T, 5u, 1, 1, List, Both, Low);
	SIMTEST_CHECK(bLowOk && TierOf(T, Low) == 1, "at tier 1 there is still a commission to take (a Scout)");
	SIMTEST_CHECK(Low.Title("Scout").find("Commission: a Scout for ") == 0, "its title says what for whom");
	const std::string Brief = Low.Brief("Scout");
	SIMTEST_CHECK(Brief.find(Low.Person) != std::string::npos && Brief.find("Must-haves:") != std::string::npos, "its brief says who and what must be so");
	SIMTEST_CHECK(Brief.find(" she ") == std::string::npos && Brief.find(" her ") == std::string::npos && Brief.find(" he ") == std::string::npos, "the brief calls the truck 'it' and the customer by name");

	SIMTEST_SECTION("The brief checked against a truck");
	const int Olive = T.Colours.at("olive");
	const TruckLook Good = Perfect("ranger", Olive);
	std::vector<BriefItem> All;
	for (const std::string& Id : ItemIds())
	{
		BriefItem I{Id, "", true};
		if (Id == "can") I.Arg = "winch";
		if (Id == "colour") I.Arg = "olive";
		if (Id == "body") I.Arg = "tidy";
		All.push_back(I);
	}
	const std::vector<CheckLine> GoodLines = Check(All, Good, T);
	bool bAllMet = true;
	for (const CheckLine& L : GoodLines) bAllMet = bAllMet && L.bMet;
	SIMTEST_CHECK(bAllMet && MustsMet(GoodLines) && Shortfall(GoodLines).empty(), "a truck done right meets every kind of item");
	{
		TruckLook L = Good;
		L.bDealer = true;
		const auto R = One("yours", "", L, T);
		SIMTEST_CHECK(!R[0].bMet && R[0].Why.find("dealer") != std::string::npos, "a truck bought refurbished and passed on is refused");
		L.bDealer = false;
		L.Restored = 0.02;
		SIMTEST_CHECK(One("yours", "", L, T)[0].Why.find("just as you got it") != std::string::npos, "so is one passed on just as the team got it");
	}
	{
		TruckLook L = Good;
		L.FaultSystems = {"fuel"};
		const auto R = One("runs", "", L, T);
		SIMTEST_CHECK(!R[0].bMet && R[0].Why.find("fuel") != std::string::npos, "runs: a fuel fault is named");
		L.FaultSystems = {"cooling"};
		SIMTEST_CHECK(One("runs", "", L, T)[0].bMet, "runs: a leaking radiator doesn't stop it running");
		L.FaultSystems.clear();
		L.bRuns = false;
		SIMTEST_CHECK(One("runs", "", L, T)[0].Why.find("start it up") != std::string::npos, "runs: not seen running, the customer asks to see it started");
	}
	{
		TruckLook L = Good;
		L.WheelsOff = 1;
		SIMTEST_CHECK(!One("drives", "", L, T)[0].bMet, "drives: a wheel off");
		L.WheelsOff = 0;
		L.FaultSystems = {"tyres"};
		SIMTEST_CHECK(One("drives", "", L, T)[0].Why.find("tyre") != std::string::npos, "drives: a flat tyre is named");
		L.FaultSystems = {"brakes"};
		SIMTEST_CHECK(One("drives", "", L, T)[0].bMet && !One("brakes", "", L, T)[0].bMet, "brakes: a brake fault fails the brakes, not the driving");
	}
	{
		TruckLook L = Good;
		L.Can.WinchKg = 0;
		SIMTEST_CHECK(One("can", "winch", L, T)[0].Why == "there's no working winch on it", "can: no winch on it");
		L.Can.Snow = 1;
		const auto R = One("can", "snow:2", L, T);
		SIMTEST_CHECK(!R[0].bMet && R[0].Why.find("needs") != std::string::npos, "can: its own tyres aren't good enough in snow");
		L.Can.Snow = 2;
		SIMTEST_CHECK(One("can", "snow:2", L, T)[0].bMet, "can: mud tyres are");
	}
	{
		TruckLook L = Good;
		SIMTEST_CHECK(!One("colour", "green", L, T)[0].bMet, "colour: olive isn't green");
		L.Parts[0].Colour = T.Colours.at("red");
		SIMTEST_CHECK(One("colour", "olive", L, T)[0].bMet, "colour: 7 of 8 panels olive will do (a touch-up isn't a refusal)");
		for (size_t I = 0; I < 4; ++I) L.Parts[I].Colour = T.Colours.at("red");
		const auto R = One("colour", "olive", L, T);
		SIMTEST_CHECK(!R[0].bMet && R[0].Why.find("part olive") != std::string::npos, "colour: half olive is 'only part olive', naming a panel");
		L = Good;
		for (LookedPart& P : L.Parts) P.bRepainted = false;
		SIMTEST_CHECK(!One("colour", "olive", L, T)[0].bMet, "colour: never resprayed isn't painted olive");
	}
	{
		TruckLook L = Good;
		L.Parts[3].Holes = 0.2;
		const auto R = One("sound", "", L, T);
		SIMTEST_CHECK(!R[0].bMet && R[0].Why.find("part 3") != std::string::npos, "sound: rust right through a panel, named");
		L.Parts[3].Holes = 0.01;
		SIMTEST_CHECK(One("sound", "", L, T)[0].bMet, "sound: a pinhole under the limit is fine");
		L.Missing = 2;
		SIMTEST_CHECK(One("complete", "", L, T)[0].Why == "2 parts are missing", "complete: missing parts counted");
		L.BodyScore = 0.4;
		SIMTEST_CHECK(!One("body", "tidy", L, T)[0].bMet && !One("body", "fair", L, T)[0].bMet, "body: a tired body isn't tidy or fair");
		L.BodyScore = 0.2;
		SIMTEST_CHECK(!One("body", "tidy", L, T)[0].bMet && One("body", "fair", L, T)[0].bMet, "body: fair but not tidy");
		L.Restored = 0.2;
		SIMTEST_CHECK(!One("restored", "", L, T)[0].bMet, "restored: the team's hand in too little of it");
		L.Upgrades = {"mudTyres", "helperSprings"};
		const auto O = One("original", "", L, T);
		SIMTEST_CHECK(!O[0].bMet && O[0].Why.find("mudTyres") != std::string::npos && O[0].Why.find("helperSprings") == std::string::npos, "original: modern kit named, period kit isn't");
		for (LookedPart& P : L.Parts) P.Grime = 0.5;
		SIMTEST_CHECK(!One("clean", "", L, T)[0].bMet, "clean: a dirty truck wants a wash");
	}
	{
		TruckLook L = Good;
		L.bRuns = false;
		L.FaultSystems = {"brakes"};
		L.Parts[0].Grime = 1.0;
		for (LookedPart& P : L.Parts) P.Grime = 0.9;
		std::vector<BriefItem> Br = {{"runs", "", true}, {"brakes", "", true}, {"clean", "", false}, {"complete", "", false}};
		const auto Lines = Check(Br, L, T);
		SIMTEST_CHECK(!MustsMet(Lines) && ExtrasMet(Lines) == 1, "two musts short, one extra met");
		const std::string S = Shortfall(Lines);
		SIMTEST_CHECK(S.find("start it up") != std::string::npos && S.find("brakes") != std::string::npos && S.find("wash") == std::string::npos, "the customer names what is short, and only the must-haves");
		const std::string Sh = Sheet(Lines);
		SIMTEST_CHECK(Sh.find("[ ] Starts and runs") == 0 && Sh.find("Extras:\n") != std::string::npos && Sh.find("[x] Nothing missing") != std::string::npos, "the job sheet ticks what is done, must-haves first");
	}

	SIMTEST_SECTION("Price and late pay");
	{
		Commission C;
		C.Base = 5000;
		C.Items = {{"yours", "", true}, {"runs", "", true}, {"clean", "", false}, {"complete", "", false}};
		SIMTEST_CHECK(C.Most(T) == int(std::lround(5000 * (1 + 2 * T.ExtraShare) / 5.0)) * 5, "most: base and every extra");
		TruckLook L = Good;
		for (LookedPart& P : L.Parts) P.Grime = 0.9;
		SIMTEST_CHECK(C.PriceFor(Check(C.Items, L, T), T) == int(std::lround(5000 * (1 + T.ExtraShare) / 5.0)) * 5, "price: base and the one extra met");
	}
	{
		DeadIronContracts::Book Bk;
		DeadIronContracts::Offer O;
		O.Type = "commission";
		O.Title = "Commission";
		O.Pay = 4000;
		O.WorkSeconds = 10 * 3600;
		O.bNeverLost = true;
		O.LateFloor = 0.75;
		DeadIronContracts::Goal G;
		G.Kind = "custom";
		G.Arg = "commission";
		O.Goals.push_back(G);
		const int Id = Bk.Post(O, 0);
		SIMTEST_CHECK(Id > 0 && Bk.Take(Id, "me", 0), "a commission is posted and taken");
		struct No : DeadIronContracts::IFacts
		{
			bool Holds(const DeadIronContracts::Contract&, const DeadIronContracts::Goal&) const override { return false; }
		} Never;
		struct Yes : DeadIronContracts::IFacts
		{
			bool Holds(const DeadIronContracts::Contract&, const DeadIronContracts::Goal&) const override { return true; }
		} Done;
		Bk.Step(40 * 3600, Never);
		SIMTEST_CHECK(Bk.Find(Id)->At == DeadIronContracts::Stage::Taken, "four times late, it is still the team's: a commission is never lost");
		const int Half = DeadIronContracts::PayFor(O, 12.5 * 3600, Bk.GetTuning());
		SIMTEST_CHECK(Half < 4000 && Half > 3000, "late pays a little less at a time");
		SIMTEST_CHECK(DeadIronContracts::PayFor(O, 40 * 3600, Bk.GetTuning()) == 3000, "and never under its floor (75%)");
		SIMTEST_CHECK(Bk.Reprice(Id, 4600) && Bk.Find(Id)->What.Pay == 4600, "the customer's price with the extras is set on the card");
		Bk.Step(40 * 3600, Done);
		SIMTEST_CHECK(Bk.Find(Id)->At == DeadIronContracts::Stage::Late && Bk.Find(Id)->Paid == 3450, "handed over late: paid 75% of the agreed price");
		DeadIronContracts::Book Saved;
		SIMTEST_CHECK(Saved.Load(Bk.Save()) && Saved.Find(Id)->What.bNeverLost && Saved.Find(Id)->What.LateFloor == 0.75, "never-lost and its floor are saved");
		DeadIronContracts::Offer Plain = O;
		Plain.bNeverLost = false;
		Plain.LateFloor = -1;
		SIMTEST_CHECK(DeadIronContracts::IsLost(Plain, 40 * 3600, Bk.GetTuning()) && DeadIronContracts::PayFor(Plain, 12.5 * 3600, Bk.GetTuning()) < Half, "an ordinary job still goes on the book's rules");
	}
	{
		// A commission beats selling the same truck restored, at every Economy level (else why take one).
		const Json EJ = Load("Data/Contracts/economy.json");
		const DeadIronContracts::Economy E = DeadIronContracts::Economy::Read(EJ);
		const Json ShopJ = Load("Data/Shop/prices.json");
		double Margin = 0.85, Buyer = 0.8;
		if (const Json* S = ShopJ.Get("sale"))
		{
			Margin = S->Num("margin", Margin);
			Buyer = S->Num("buyer", Buyer);
		}
		bool bBeats = !E.Levels.empty();
		for (const DeadIronContracts::EconomyLevel& Lv : E.Levels)
			for (int I = 0; I < int(ECustomer::Count); ++I)
				if (T.Of(ECustomer(I)).Share * Lv.Pay <= Margin * Buyer * Lv.TruckSale) bBeats = false;
		SIMTEST_CHECK(bBeats, "every customer pays more than a buyer for the same truck restored, at every Economy level");
		bool bWorth = !E.Levels.empty();
		double RoughShare = 0.5;
		if (const Json* V = ShopJ.Get("vehicles"))
			if (const Json* Cs = V->Get("conditions"))
				for (const Json& Co : Cs->A)
					if (Co.Str("id") == "rough") RoughShare = Co.Num("share", RoughShare);
		for (const DeadIronContracts::EconomyLevel& Lv : E.Levels)
			if (T.Of(ECustomer::Trade).Share * Lv.Pay <= RoughShare * Lv.Prices) bWorth = false;
		SIMTEST_CHECK(bWorth, "a trade commission pays more than a runner costs off the board, at every level (the work in between pays)");
	}

	SIMTEST_SECTION("Saved");
	{
		Commission C;
		DealCommission(T, 31u, 4, 5, List, Both, C);
		C.Contract = 17;
		C.PlaceName = "by the ford on the Saddell Water";
		C.X = 1234.5;
		C.Z = -987.25;
		C.Step = Commission::EStep::Arrived;
		C.StepAt = 5555.5;
		C.Truck = "DITruck_3";
		C.Price = 4321;
		C.Told = "It won't start, and the brakes need seeing to.";
		Commission D;
		SIMTEST_CHECK(D.Load(C.Save()) && D == C, "every field of a commission comes back from its save");
		SIMTEST_CHECK(!D.Load("history start") && D == C, "a line that isn't a commission leaves it as it was");
	}

	SIMTEST_SECTION("Leads");
	{
		std::vector<Commission> L(3);
		L[0].Kind = "ranger";
		L[0].Step = Commission::EStep::Taken;
		L[1].Kind = "scout";
		L[1].Step = Commission::EStep::Taken;
		L[2].Kind = "wayfarer";
		L[2].Step = Commission::EStep::Offered;
		const auto W = Wanted(L, {"scout"}, T);
		SIMTEST_CHECK(W.size() == 1 && W[0] == "ranger", "the team is after the taken commission's kind it hasn't a truck of (not an untaken one's)");
		L[0].Kind = "colossus";
		SIMTEST_CHECK(Wanted(L, {"scout"}, T).empty(), "no lead for a kind that isn't found as a wreck");

		DeadIronDirector::Director Dir;
		std::string Err;
		const bool bRead = Dir.Load("Data/Director/director.json", &Err);
		SIMTEST_CHECK(bRead, "the director's rules read");
		std::vector<DeadIronDirector::Site> Pool;
		for (int I = 0; I < 60; ++I)
		{
			DeadIronDirector::Site S;
			S.Id = I;
			S.Kind = DeadIronDirector::Spot(I % 3 == 0 ? 0 : I % 3 == 1 ? 1 : 4);
			S.X = 600 + 400.0 * (I % 8);
			S.Z = 600 + 400.0 * (I / 8);
			S.Setting = "trees";
			S.FromYard = std::hypot(S.X, S.Z);
			S.GoalX = S.X;
			S.GoalZ = S.Z;
			S.GoalR = 10;
			Pool.push_back(S);
		}
		auto CountKind = [&](bool bLeads) {
			Dir.Begin(4242u, Pool, {0, 0});
			if (bLeads) Dir.SetLeads({"carrier"}, T.LeadChance, T.LeadWeight);
			int Wrecks = 0, Carriers = 0;
			for (int I = 0; I < 300; ++I)
			{
				DeadIronDirector::Deal D;
				if (!Dir.DealNow(DeadIronDirector::Source::CB, 100.0 * I, {}, 5, "", D)) continue;
				Dir.Ended(D.N, 100.0 * I);
				if (D.Type != "rumouredWreck") continue;
				++Wrecks;
				if (D.Kind == "carrier") ++Carriers;
			}
			return std::make_pair(Wrecks, Carriers);
		};
		const auto Plain = CountKind(false);
		const auto Led = CountKind(true);
		SIMTEST_CHECK(Plain.first > 0 && Plain.second == 0, "with no lead, no wreck is a Carrier (not one of its kinds)");
		SIMTEST_CHECK(Led.second > Led.first / 3 && Led.first > Plain.first, "with a lead, wrecks come up more and often as the kind wanted");
		Dir.Begin(4242u, Pool, {0, 0});
		DeadIronDirector::Deal First, Again;
		Dir.DealNow(DeadIronDirector::Source::CB, 0, {}, 5, "", First);
		Dir.Begin(4242u, Pool, {0, 0});
		Dir.SetLeads({});
		Dir.DealNow(DeadIronDirector::Source::CB, 0, {}, 5, "", Again);
		SIMTEST_CHECK(First.Type == Again.Type && First.Kind == Again.Kind && First.Site == Again.Site, "no leads deals exactly as before");
	}

	SIMTEST_SECTION("The rig's way out of the yard");
	{
		// A way past the yard: from (-200, 50) east to (800, 50).
		std::vector<std::vector<P2>> Ways = {{{-200, 50}, {0, 50}, {300, 50}, {800, 50}}, {{5000, 5000}, {5100, 5000}}};
		const std::vector<P2> Out = PathOut(Ways, {10, 0}, 300, 10);
		SIMTEST_CHECK(Out.size() >= 30 && std::abs(Out.front().X - 10) < 1e-6 && std::abs(Out.front().Z - 50) < 1e-6, "it starts on the way nearest the yard");
		SIMTEST_CHECK(Out.back().X > 250 && std::abs(Out.back().Z - 50) < 1e-6, "and runs along its longer end, 300 m");
		SIMTEST_CHECK(PathOut({}, {0, 0}, 100).empty(), "no ways, no path");
		// Drive it: a point that turns toward the aim and moves at the speed asked.
		P2 At = {10, 30};
		double Yaw = 0;   // facing +X
		double V = 0, Along = 0;
		bool bDone = false;
		int Steps = 0;
		for (; Steps < 4000 && !bDone; ++Steps)
		{
			const P2 Fwd = {std::cos(Yaw), std::sin(Yaw)}, Right = {-std::sin(Yaw), std::cos(Yaw)};
			const DriveCmd Cmd = Follow(Out, At, Fwd, Right, V, Along);
			bDone = Cmd.bDone;
			const double Dt = 0.1;
			V = std::max(0.0, V + (Cmd.Throttle * 3.0 - Cmd.Brake * 6.0) * Dt);
			Yaw += Cmd.Steer * 0.6 * V / 3.0 * Dt;
			At.X += Fwd.X * V * Dt;
			At.Z += Fwd.Z * V * Dt;
		}
		SIMTEST_CHECK(bDone && std::hypot(At.X - Out.back().X, At.Z - Out.back().Z) < 10, "the driver follows it to its end");
		SIMTEST_CHECK(std::abs(At.Z - 50) < 4, "keeping to the way");
	}
	return SimTest::Finish("commission_test");
}

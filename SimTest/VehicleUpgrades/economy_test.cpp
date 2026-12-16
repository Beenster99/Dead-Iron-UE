// The game's economy (Docs/Contracts.md "The Economy setting"; grew out of vehicle upgrades stage V6's
// career test, 9 Dec 2026, when the person approved the 1980 benchmark: a pound in the game is a 1980
// British pound, an hour of play about one working day).
//  - one scale: tools and kit come to about 800 pounds the lot, a first job's basic kit to about 140,
//    a truck bought refurbished is ten hours or more of tier 1 pay, finding and restoring a truck costs
//    less than a runner, and a runner less than a refurbished one;
//  - the Economy setting's three levels (Data/Contracts/economy.json) are in order, Fair is the default,
//    every level's start money buys the basic kit, and only the hardest has rent and wants a survey
//    before a manual;
//  - a contract book on a level: its start money, its pay, the rent coming due, and a save keeping both;
//  - every vehicle upgrade is sold from a contract tier 1..5 and costs no more than a dozen hours of the
//    average pay of that tier's contracts; what each contract type needs is on sale by its tier;
//  - scripted careers from the start's Scout to the whole list (Data/VehicleUpgrades/career.json) for a
//    player who restores, one who buys runners and one who buys refurbished, on every level: the
//    restorer within the level's hours, never waiting too long, and restoring always the quicker way.
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>

#include "simtest.h"
#include "Contracts/Contracts.h"
#include "Contracts/Economy.h"
#include "Shop/Catalogue.h"
#include "Upgrades/Upgrades.h"
#include "Vehicle/SimJson.h"
#include "VehicleUpgrades/Career.h"
#include "VehicleUpgrades/VehicleUpgrades.h"

using namespace DeadIronSim;
using namespace DeadIronVehicleUpgrades;
namespace DC = DeadIronContracts;

int main()
{
	std::string Err;
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());
	Json TypesJ, TuneJ, PricesJ, CareerJ, EconJ, ShopPricesJ, ShedJ;
	SIMTEST_CHECK(Json::ParseFile("Data/Contracts/types.json", TypesJ, &Err), "the contract types read");
	SIMTEST_CHECK(Json::ParseFile("Data/Contracts/tuning.json", TuneJ, &Err), "the contract tuning reads");
	SIMTEST_CHECK(Json::ParseFile("Data/Contracts/prices.json", PricesJ, &Err), "the noticeboard's prices read");
	SIMTEST_CHECK(Json::ParseFile("Data/Contracts/economy.json", EconJ, &Err), "economy.json reads");
	SIMTEST_CHECK(Json::ParseFile("Data/Shop/prices.json", ShopPricesJ, &Err), "the shop's prices read");
	SIMTEST_CHECK(Json::ParseFile("Data/VehicleUpgrades/career.json", CareerJ, &Err), "career.json reads");
	DeadIronUpgrades::FCatalogue Shed;
	SIMTEST_CHECK(Json::ParseFile("Data/Upgrades/upgrades.json", ShedJ, &Err) && Shed.Read(ShedJ, &Err), ("the shed upgrades read " + Err).c_str());
	const std::vector<DC::TypeDef> Types = DC::ReadTypes(TypesJ);
	const DC::Tuning Tune = DC::Tuning::Read(TuneJ);
	const DC::Economy Econ = DC::Economy::Read(EconJ);
	CareerSpec Spec;
	SIMTEST_CHECK(Spec.Load(CareerJ, &Err), ("career.json loads " + Err).c_str());
	std::map<std::string, int> TruckPrice;
	int Crane = 0;
	if (const Json* K = PricesJ.Get("kinds"))
		for (const auto& KV : K->O)
		{
			if (KV.first == "crane") Crane = int(KV.second.N);
			else TruckPrice[KV.first] = int(KV.second.N);
		}
	SIMTEST_CHECK(!Types.empty() && !TruckPrice.empty(), "contract types and truck prices");
	SIMTEST_CHECK(!PricesJ.Bool("firstFree", true), "no truck is free: every game starts with the Scout instead");

	// A contract whose parts the customer pays for at book price (types.json partsAtBook, the diesel conversion)
	// pays the labour, and the player keeps what they save by fitting reconditioned parts instead of new: about
	// half the time one is in stock, so half of the gap between new and reconditioned.
	DeadIronShop::Catalogue Parts;
	SIMTEST_CHECK(Parts.BuildFromFiles("Data", &Err), "the parts book builds");
	const auto PartsMargin = [&](const DC::TypeDef& T) {
		if (T.PartsKind.empty()) return 0.0;
		double Gap = 0;
		for (const std::string& Place : T.PartsPlaces)
			if (const DeadIronShop::Item* I = Parts.ForPlace(T.PartsKind, Place))
				Gap += Parts.Price(*I) - Parts.Price(*I, DeadIronShop::EGrade::Recon);
		return Gap * 0.5;
	};
	// What each contract earns the yard: its pay, plus that margin (the careers below are played on these).
	std::vector<DC::TypeDef> Earned = Types;
	for (DC::TypeDef& T : Earned)
		if (const double M = PartsMargin(T); M > 0)
		{
			std::printf("  %s: labour %d, plus about %.0f kept by fitting reconditioned parts\n", T.Id.c_str(), T.Pay, M);
			T.Pay += int(std::lround(M));
		}

	// Each tier's pay by the hour: its contract types' pay (and parts margin) over the hours they take.
	double Rate[6] = {0, 0, 0, 0, 0, 0};
	for (int Tier = 1; Tier <= 5; Tier++)
	{
		double Pay = 0, Hours = 0;
		for (const auto& T : Earned)
			if (T.Tier == Tier) Pay += T.Pay, Hours += T.WorkMinutes / 60.0 * Spec.WorkShare + Spec.TravelHours;
		Rate[Tier] = Hours > 0 ? Pay / Hours : 0;
		std::printf("  tier %d: about %.0f pounds an hour of work\n", Tier, Rate[Tier]);
		SIMTEST_CHECK(Rate[Tier] > 0, ("tier " + std::to_string(Tier) + " has contracts").c_str());
	}

	// --- One scale: 1980 prices ---
	std::map<std::string, int> Kit;
	int KitAll = 0;
	if (const Json* K = ShopPricesJ.Get("kit"))
		for (const auto& KV : K->O) Kit[KV.first] = int(KV.second.N), KitAll += int(KV.second.N);
	std::printf("  every tool and piece of kit: %d pounds\n", KitAll);
	SIMTEST_CHECK(KitAll >= 700 && KitAll <= 950, ("tools and kit come to about 800 pounds the lot (" + std::to_string(KitAll) + ")").c_str());
	int Basic = 0;
	for (const std::string& Id : Econ.BasicKit)
	{
		const auto It = Kit.find(Id);
		SIMTEST_CHECK(It != Kit.end(), ("the basic kit's " + Id + " is sold").c_str());
		if (It != Kit.end()) Basic += It->second;
	}
	std::printf("  a first job's basic kit: %d pounds\n", Basic);
	SIMTEST_CHECK(Basic >= 100 && Basic <= 200, ("a first job's basic kit comes to about 140 pounds (" + std::to_string(Basic) + ")").c_str());
	SIMTEST_CHECK(Crane >= 100 && Crane <= 250, "the engine crane is about its 1980 price (150 pounds)");
	SIMTEST_CHECK(std::fabs(ShopPricesJ.Num("scale") - 0.6) < 0.11, "parts are about 60% of Dead Iron's list");
	// The order sheet's conditions: runner 50%, won't run 25%, wreck 8% of refurbished.
	std::map<std::string, double> Share;
	if (const Json* V = ShopPricesJ.Get("vehicles"))
		if (const Json* C = V->Get("conditions"); C && C->IsArray())
			for (const Json& R : C->A) Share[R.Str("id")] = R.Num("share");
	SIMTEST_CHECK(Share.count("new") && Share.count("rough") && Share.count("dead") && Share.count("wreck"), "the order sheet has its four conditions");
	SIMTEST_CHECK(Share["new"] == 1.0 && Share["rough"] < Share["new"] && Share["dead"] < Share["rough"] && Share["wreck"] < Share["dead"], "each condition cheaper than the one above it");
	for (const auto& KV : TruckPrice)
	{
		if (KV.first == "boxtrailer" || KV.first == "cartrailer" || KV.first == "sixty") continue;   // (trailers: nothing to restore)
		const double Restored = KV.second * (Share["wreck"] + Spec.PartsShare);
		SIMTEST_CHECK(Restored < KV.second * Share["rough"], (KV.first + ": a wreck and its parts cost less than a runner").c_str());
		SIMTEST_CHECK(KV.second >= 10.0 * Rate[1], (KV.first + ": bought refurbished, ten hours or more of tier 1 pay").c_str());
	}
	SIMTEST_CHECK(TruckPrice.count("scout") && TruckPrice["scout"] >= 2000 && TruckPrice["scout"] <= 3000, "a refurbished Scout is about 2,400 pounds");
	SIMTEST_CHECK(TruckPrice.count("colossus") && TruckPrice["colossus"] > TruckPrice["scout"], "the heavies above the light trucks");
	// Shed upgrades: none dearer than 8 hours of tier 4 pay, the pit and the hoist where they were.
	for (const DeadIronUpgrades::FUpgrade& U : Shed.All())
		SIMTEST_CHECK(U.Price <= 8.0 * Rate[4], (U.Id + ": " + std::to_string(U.Price) + " pounds, within 8 hours of tier 4 work").c_str());
	SIMTEST_CHECK(Shed.Find("inspection_pit") && Shed.Find("inspection_pit")->Price == 3000 && Shed.Find("overhead_hoist") && Shed.Find("overhead_hoist")->Price == 2500,
		"the pit (3,000) and the hoist (2,500) stay as they were");

	// --- The Economy setting's levels ---
	SIMTEST_CHECK(Econ.Levels.size() == 3, "three Economy levels");
	SIMTEST_CHECK(Econ.Find(Econ.Default).Id == "fair" && Econ.Default == "fair", "Fair is the default");
	SIMTEST_CHECK(Econ.Find("nonsense").Id == "fair", "an unknown level plays as the default");
	const std::set<std::string> Fixes = {"neglectedSound", "neglectedFault", "random"};
	for (size_t I = 0; I < Econ.Levels.size(); ++I)
	{
		const DC::EconomyLevel& L = Econ.Levels[I];
		std::printf("  %-8s start %4d, pay x%.2f, prices x%.2f, fuel x%.2f, rent %d every %.0f h, books %s\n", L.Name.c_str(), L.StartMoney, L.Pay, L.Prices, L.Prices * L.Fuel, L.Rent,
			L.RentHours, L.bBooksNeedDiscovery ? "as discovered" : "everything");
		SIMTEST_CHECK(!L.Name.empty() && !L.About.empty(), (L.Id + ": a name and words for the menu").c_str());
		SIMTEST_CHECK(L.StartMoney >= DC::Dear(Basic, L) + 50, (L.Id + ": the start money buys the basic kit with some over").c_str());
		SIMTEST_CHECK(Share.count(L.StartCondition) && Fixes.count(L.StartFix), (L.Id + ": the start Scout's condition and fault are known ones").c_str());
		SIMTEST_CHECK((L.Rent > 0) == (L.Id == "hard"), (L.Id + ": rent on Hard up only").c_str());
		// (New vehicles plan N0b, Docs/Discovery.md: the book shows only what the team has discovered, on every level.)
		SIMTEST_CHECK(L.bBooksNeedDiscovery, (L.Id + ": the parts book, manuals and fault board show only what has been discovered").c_str());
		if (I == 0) continue;
		const DC::EconomyLevel& E = Econ.Levels[I - 1];
		SIMTEST_CHECK(L.StartMoney < E.StartMoney && L.Pay < E.Pay && L.Prices > E.Prices && L.LateFloor < E.LateFloor && L.PartSale < E.PartSale && L.Stock < E.Stock,
			(E.Id + " to " + L.Id + ": every lever harder").c_str());
	}
	{
		const DC::EconomyLevel& Fair = Econ.Find("fair");
		SIMTEST_CHECK(Fair.StartMoney == 500 && Fair.Pay == 1.0 && Fair.Prices == 1.0 && Fair.StartCondition == "rough" && Fair.StartFix == "neglectedFault",
			"Fair: 500 pounds and a rough runner Scout with one small fault, at list prices");
		SIMTEST_CHECK(Econ.Find("flush").StartMoney == 1000, "Flush: the person's 1,000 pounds");
		// (A truck bought and sold back untouched, or a part bought used and sold, never makes money on any
		// level: the sale's share of the board price stays under what the board charges.)
		for (const DC::EconomyLevel& L : Econ.Levels)
			SIMTEST_CHECK(0.8 * L.TruckSale < L.Prices && ShopPricesJ.Get("trade")->Num("sell") * L.PartSale < ShopPricesJ.Num("used") * L.Prices,
				(L.Id + ": nothing bought sells back for more").c_str());
		SIMTEST_CHECK(DC::Dear(100, Econ.Find("hard"), true) == 230 && DC::Dear(100, Econ.Find("flush")) == 85 && DC::Dear(0, Fair) == 0, "a price on a level: list times prices (and fuel)");
	}

	// --- A book on a level ---
	{
		const DC::EconomyLevel& Hard = Econ.Find("hard");
		DC::Book Bk(Tune);
		DC::Offer Card;
		Card.Type = "towHome";
		Card.Title = "Posted before the level";
		Card.Pay = 300;
		Card.Goals.push_back({});
		const int Early = Bk.Post(Card, 0.0);
		SIMTEST_CHECK(Bk.Begin(DC::OnLevel(Tune, Hard), Hard.Id), "a new game's book begins on its level");
		SIMTEST_CHECK(Bk.Purse() == Hard.StartMoney && DC::EconomyOf(Bk) == "hard", "the purse at the level's start money, the level remembered");
		SIMTEST_CHECK(Bk.Find(Early) && Bk.Find(Early)->What.Pay == 240, "a card already on the board repriced to the level's pay");
		const int Later = Bk.Post(Card, 10.0);
		SIMTEST_CHECK(Bk.Find(Later) && Bk.Find(Later)->What.Pay == 240, "a card posted on Hard up pays 80% (to the nearest 5 pounds)");
		struct None : DC::IFacts
		{
			bool Holds(const DC::Contract&, const DC::Goal&) const override { return false; }
		} No;
		Bk.Advance(Hard.RentHours * 3600.0 + 1.0);
		Bk.Step(Bk.Clock(), No);
		SIMTEST_CHECK(Bk.RentsTaken() == 1 && Bk.Purse() == Hard.StartMoney - Hard.Rent, "a week of play takes the yard's rent");
		Bk.Advance(Hard.RentHours * 3600.0 * 3.0);
		Bk.Step(Bk.Clock(), No);
		SIMTEST_CHECK(Bk.RentsTaken() == 4 && Bk.Purse() == 0, "rent the purse can't cover is let go: never in debt");
		DC::Book Loaded(DC::OnLevel(Tune, Econ.Find("fair")));
		SIMTEST_CHECK(Loaded.Load(Bk.Save()) && DC::EconomyOf(Loaded) == "hard" && Loaded.RentsTaken() == 4, "a saved game keeps its level and the rents taken");
		DC::Book Old(Tune);
		SIMTEST_CHECK(Old.Charge("a part", 10, 0.0) && !Old.Begin(DC::OnLevel(Tune, Hard), Hard.Id), "a book something was bought from has begun already");
		SIMTEST_CHECK(Econ.Find(DC::EconomyOf(Old)).Id == "fair", "a game from before the setting plays on Fair");
	}

	// --- Vehicle upgrades by tier (stage V6) ---
	int PerTier[6] = {0, 0, 0, 0, 0, 0};
	for (const Upgrade& U : B.List)
	{
		SIMTEST_CHECK(U.Tier >= 1 && U.Tier <= 5, (U.Id + ": sold from a tier 1..5").c_str());
		PerTier[U.Tier]++;
		const double Hours = U.Price / Rate[U.Tier];
		SIMTEST_CHECK(Hours <= 12.0, (U.Id + ": " + std::to_string(U.Price) + " pounds is " + std::to_string(int(Hours)) + " hours of tier " + std::to_string(U.Tier) + " work (12 at most)").c_str());
	}
	for (int Tier = 1; Tier <= 5; Tier++)
	{
		std::printf("  tier %d: %d upgrades come on sale\n", Tier, PerTier[Tier]);
		SIMTEST_CHECK(PerTier[Tier] > 0, ("something comes on sale at tier " + std::to_string(Tier)).c_str());
	}
	for (const auto& T : Types)
	{
		const int At = TierToDo(Spec, B, T.Id);
		SIMTEST_CHECK(At > 0, (T.Id + ": what it needs is sold somewhere").c_str());
		SIMTEST_CHECK(At <= T.Tier, (T.Id + " (tier " + std::to_string(T.Tier) + "): what it needs is on sale only from tier " + std::to_string(At)).c_str());
	}
	for (const auto& KV : Spec.Needs)
	{
		bool bKnown = false;
		for (const auto& T : Types) bKnown = bKnown || T.Id == KV.first;
		SIMTEST_CHECK(bKnown, ("career.json needs: " + KV.first + " is a contract type").c_str());
	}
	// The list is every truck on the board (or had from the start), and the rest are priced.
	std::map<std::string, int> Other;
	Other["kit:all"] = KitAll;
	for (const std::string& F : Spec.Fleet)
		if (F.rfind("shed:", 0) == 0)
		{
			const DeadIronUpgrades::FUpgrade* U = Shed.Find(F.substr(5));
			SIMTEST_CHECK(U != nullptr, ("career.json: " + F + " is a shed upgrade").c_str());
			if (U) Other[F] = U->Price;
		}
	for (const auto& KV : TruckPrice)
	{
		// (A find is never bought from the board, so no career buys one: Docs/NewVehicles.md.)
		if (SimTest::KindFindOnly(KV.first)) continue;
		bool bIn = false;
		for (const std::string& F : Spec.Fleet) bIn = bIn || F == "kind:" + KV.first;
		for (const std::string& K : Spec.Start) bIn = bIn || K == KV.first;
		SIMTEST_CHECK(bIn, ("the career's list has a " + KV.first).c_str());
	}

	// --- The careers ---
	for (const DC::EconomyLevel& L : Econ.Levels)
	{
		double Hours[3] = {0, 0, 0};
		for (const Style How : {Style::Restore, Style::Mix, Style::Buy})
		{
			const CareerResult R = RunCareer(Spec, B, Earned, Tune, TruckPrice, Other, L, How, Share["rough"], Share["wreck"]);
			Hours[int(How)] = R.bDone ? R.Hours : 1e9;
			std::printf("  %-8s a player who %-19s: the whole list in %5.1f h, the longest wait %4.1f h (%s)%s\n", L.Name.c_str(), StyleName(How), R.Hours, R.LongestWait,
				R.LongestFor.c_str(), R.bDone ? "" : (", STUCK: " + R.Stuck).c_str());
			if (How == Style::Restore && L.Id == "fair")
				for (const CareerStep& S : R.Bought)
					std::printf("      %5.1f h  tier %d  %-22s %6d  (purse after %d)\n", S.Hour, S.TierOpen, S.What.c_str(), S.Price, S.Purse);
			bool bNeverShort = true;
			for (const CareerStep& S : R.Bought) bNeverShort = bNeverShort && S.Purse >= 0;
			SIMTEST_CHECK(bNeverShort, (L.Id + ", " + StyleName(How) + ": the purse never goes below nothing").c_str());
			if (How == Style::Buy) continue;
			const auto Most = Spec.LevelHours.find(L.Id);
			const double Limit = Most != Spec.LevelHours.end() ? Most->second : Spec.MostHours;
			SIMTEST_CHECK(R.bDone, (L.Id + ", a player who " + StyleName(How) + ": the whole list is bought (" + R.Stuck + ")").c_str());
			SIMTEST_CHECK(R.Hours <= Limit, (L.Id + ", a player who " + StyleName(How) + ": the whole list within " + std::to_string(int(Limit)) + " hours").c_str());
			if (How == Style::Restore)
				SIMTEST_CHECK(R.LongestWait <= Spec.MostWait, (L.Id + ", a player who " + StyleName(How) + ": never more than " + std::to_string(int(Spec.MostWait)) + " hours to the next thing (" + R.LongestFor + ")").c_str());
		}
		// (On Flush money is easy and time is what runs short, so restoring only has to keep up there.)
		if (L.Id == "flush")
			SIMTEST_CHECK(Hours[int(Style::Restore)] <= Hours[int(Style::Buy)] * 1.05, "flush: restoring keeps up with buying refurbished");
		else
			SIMTEST_CHECK(Hours[int(Style::Restore)] < Hours[int(Style::Mix)] && Hours[int(Style::Mix)] < Hours[int(Style::Buy)],
				(L.Id + ": restoring is the quickest way to a fleet, buying refurbished the slowest").c_str());
	}
	{
		std::map<std::string, double> Took;
		for (const DC::EconomyLevel& L : Econ.Levels) Took[L.Id] = RunCareer(Spec, B, Earned, Tune, TruckPrice, Other, L, Style::Restore, Share["rough"], Share["wreck"]).Hours;
		SIMTEST_CHECK(Took["flush"] < Took["fair"] && Took["fair"] < Took["hard"], "Flush is quicker than Fair, and Fair than Hard up");
	}

	// A team with only the Scout can't do a low loader collect, and can once the Carrier is bought.
	Have H;
	H.Kinds.insert("scout");
	H.Trucks = 1;
	SIMTEST_CHECK(CanDo(Spec, H, "towHome") && !CanDo(Spec, H, "lowLoader") && !CanDo(Spec, H, "engineOut"), "a lone Scout: a tow home, not a low loader or an engine out");
	H.Kinds.insert("carrier");
	H.Trucks = 2;
	H.Ups.insert("loadingCrane");
	SIMTEST_CHECK(CanDo(Spec, H, "lowLoader") && CanDo(Spec, H, "engineOut") && !CanDo(Spec, H, "incident"), "with the Carrier and a crane: a low loader and an engine out, not yet an incident");

	return SimTest::Finish("economy_test");
}

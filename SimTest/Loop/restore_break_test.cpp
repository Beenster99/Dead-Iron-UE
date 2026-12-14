// Closing the game loop, stage L3: restore or break (Docs/RestoreOrBreak.md). Scarce big parts by a kind's
// rarity (the shop refuses one it hasn't got and offers the order), the survey's three-way verdict, the stores
// of salvaged parts and what the team's trucks want, and wants on the CB.
#include "simtest.h"

#include "Loop/Scarcity.h"
#include "Loop/Stores.h"
#include "Loop/Verdict.h"
#include "Loop/Wants.h"
#include "Shop/Catalogue.h"
#include "Shop/Trade.h"
#include "Vehicle/SimJson.h"
#include "Wreck/Survey.h"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

using namespace DeadIronLoop;
using DeadIronSim::Json;
using DeadIronSurvey::Grade;

namespace
{
Json Load(const std::string& Path)
{
	Json J;
	std::string Err;
	if (!Json::ParseFile(Path, J, &Err)) std::printf("  %s: %s\n", Path.c_str(), Err.c_str());
	return J;
}

Json Parse(const std::string& Text)
{
	Json J;
	Json::Parse(Text, J);
	return J;
}

// How many of Days the makers have it new, and Mr Hughes a used one.
int NewDays(const DeadIronShop::Item& I, int Days, const DeadIronShop::TradeTuning& T)
{
	int N = 0;
	for (int D = 0; D < Days; ++D) N += DeadIronShop::Stock(I, DeadIronShop::EGrade::New, D, T) > 0;
	return N;
}
int UsedDays(const DeadIronShop::Item& I, int Days, const DeadIronShop::TradeTuning& T)
{
	int N = 0;
	for (int D = 0; D < Days; ++D) N += DeadIronShop::Stock(I, DeadIronShop::EGrade::Used, D, T) > 0;
	return N;
}

VerdictPart Part(const std::string& Id, const std::string& Label, double Kg, int New, bool bSurveyed, Grade G, bool bBig, bool bScarce)
{
	VerdictPart P;
	P.Look.Id = Id;
	P.Look.Label = Label;
	P.Look.Mass = Kg;
	P.Look.New = New;
	P.bSurveyed = bSurveyed;
	P.G = G;
	P.bBig = bBig;
	P.bScarce = bScarce;
	P.Supply = bScarce ? "hard to come by" : "";
	P.OrderDays = bScarce ? 8 : 1;
	return P;
}
} // namespace

int main()
{
	const Json File = Load("Data/Loop/scarcity.json");
	ScarcityTuning ST;
	ST.Read(File);

	SIMTEST_SECTION("Rarity by kind");
	{
		SIMTEST_CHECK(ST.RarityOfKind("ranger") == ERarity::Common && ST.RarityOfKind("scout") == ERarity::Common, "the Ranger and the Scout are common");
		SIMTEST_CHECK(ST.RarityOfKind("drover") == ERarity::Uncommon, "the Drover is uncommon");
		SIMTEST_CHECK(ST.RarityOfKind("colossus") == ERarity::Rare && ST.RarityOfKind("thane") == ERarity::Rare, "the Colossus and the Thane are rare");
		SIMTEST_CHECK(ST.RarityOfKind("nosuchkind") == ERarity::Rare, "a kind nobody names is rare");
		// Data/Vehicles/kinds.json (the new find vehicles' file) wins over scarcity.json, and find-only beats rarity.
		ScarcityTuning K = ST;
		K.ReadKinds(Parse(R"({"kinds": {"ranger": {"rarity": "rare", "findOnly": false}, "stalwart": {"rarity": "uncommon", "findOnly": true}}})"));
		SIMTEST_CHECK(K.RarityOfKind("ranger") == ERarity::Rare, "kinds.json's rarity wins");
		SIMTEST_CHECK(K.RarityOfKind("stalwart") == ERarity::FindOnly, "a find-only kind's big parts are find-only whatever its rarity");
		SIMTEST_CHECK(K.RarityOfKind("drover") == ERarity::Uncommon, "a kind kinds.json leaves out keeps scarcity.json's");
		ERarity R;
		SIMTEST_CHECK(RarityOf("uncommon", R) && R == ERarity::Uncommon && !RarityOf("legendary", R), "rarity words read back");
		// Rules get scarcer down the list.
		for (int I = 1; I < int(ERarity::Count); ++I)
		{
			const RarityRule& A = ST.Rule(ERarity(I - 1));
			const RarityRule& B = ST.Rule(ERarity(I));
			SIMTEST_CHECK(B.NewIn < A.NewIn && B.OrderDays > A.OrderDays && B.Premium > A.Premium - 1e-9, "each rarity is scarcer, slower and dearer than the one before");
		}
	}

	SIMTEST_SECTION("Big parts");
	{
		SIMTEST_CHECK(ST.IsBig("engine", "engine", 400) && ST.IsBig("gearbox", "drivetrain", 160) && ST.IsBig("axle1", "drivetrain", 280), "engines, gearboxes and axles are big");
		SIMTEST_CHECK(ST.IsBig("screenL", "doors", 6), "glass is big whatever it weighs");
		SIMTEST_CHECK(ST.IsBig("doorL", "doors", 25) && ST.IsBig("bonnet", "front", 30), "doors and bonnets are big");
		SIMTEST_CHECK(!ST.IsBig("mirrorL", "doors", 9) && !ST.IsBig("lampL", "electrics", 2) && !ST.IsBig("wheel0", "wheels", 95), "mirrors, lamps and wheels stay on the shelf");
		SIMTEST_CHECK(!ST.IsBig("starter", "electrics", 12) && !ST.IsBig("oilFilter", "engine", 1), "service items and small parts are not big");
		SIMTEST_CHECK(!ST.IsBig("cabStep", "cab", 3), "a light cab part is not big");
		SIMTEST_CHECK(ST.ScarceRule("ranger", "gearbox", "drivetrain", 160) == nullptr, "a common truck's gearbox is not scarce");
		SIMTEST_CHECK(ST.ScarceRule("colossus", "gearbox", "drivetrain", 160) != nullptr, "a rare truck's gearbox is");
		SIMTEST_CHECK(ST.ScarceRule("colossus", "starter", "electrics", 40) == nullptr, "a rare truck's starter is not");
	}

	SIMTEST_SECTION("The shop and scarce parts");
	{
		DeadIronShop::Catalogue Plain, C;
		std::string Err;
		SIMTEST_CHECK(Plain.BuildFromFiles("Data", &Err) && C.BuildFromFiles("Data", &Err), "the catalogue builds");
		C.SetScarcity(ST);
		const DeadIronShop::TradeTuning T;
		const DeadIronShop::Item* RG = C.ForPlace("ranger", "gearbox");
		const DeadIronShop::Item* CG = C.ForPlace("colossus", "gearbox");
		const DeadIronShop::Item* DG = C.ForPlace("drover", "gearbox");
		const DeadIronShop::Item* CS = C.ForPlace("colossus", "starter");
		SIMTEST_CHECK(RG && CG && DG && CS, "the Ranger's, Drover's and Colossus's gearboxes and the Colossus's starter are in the book");
		if (RG && CG && DG && CS)
		{
			SIMTEST_CHECK(RG->bBig && !RG->bScarce && RG->Price == Plain.ForPlace("ranger", "gearbox")->Price, "the Ranger's gearbox is big, not scarce, at its list price");
			SIMTEST_CHECK(CG->bScarce && CG->Price > Plain.ForPlace("colossus", "gearbox")->Price, "the Colossus's gearbox is scarce and dearer than its list");
			SIMTEST_NEAR(CG->Price, Plain.ForPlace("colossus", "gearbox")->Price * ST.Rule(ERarity::Rare).Premium, 1.0, "by its rarity's premium");
			SIMTEST_CHECK(!CS->bScarce && CS->Price == Plain.ForPlace("colossus", "starter")->Price, "the Colossus's starter is as it was");
			SIMTEST_CHECK(DeadIronShop::Catalogue::ListOf(*CG) == Plain.ForPlace("colossus", "gearbox")->Price, "its list price is still known");
			// Common trucks mostly available, rare ones often not (the person, 9 Dec 2026).
			const int Days = 400;
			const int RN = NewDays(*RG, Days, T), DN = NewDays(*DG, Days, T), CN = NewDays(*CG, Days, T);
			std::printf("  new in on %d/%d days: Ranger gearbox %d, Drover %d, Colossus %d\n", Days, Days, RN, DN, CN);
			SIMTEST_CHECK(RN > Days * 85 / 100, "a common truck's gearbox is in nearly every day");
			SIMTEST_CHECK(DN > Days * 35 / 100 && DN < Days * 65 / 100, "an uncommon one's about half the days");
			SIMTEST_CHECK(CN < Days * 20 / 100 && CN > 0, "a rare one's on few days");
			SIMTEST_CHECK(UsedDays(*CG, Days, T) < UsedDays(*RG, Days, T), "Mr Hughes has a used one less often for a rare truck");
			// A find-only kind: never new, always to order.
			ScarcityTuning F = ST;
			F.FindOnly["colossus"] = true;
			DeadIronShop::Catalogue FC;
			FC.BuildFromFiles("Data", &Err);
			FC.SetScarcity(F);
			const DeadIronShop::Item* FG = FC.ForPlace("colossus", "gearbox");
			SIMTEST_CHECK(FG && NewDays(*FG, Days, T) == 0 && FG->OrderDays >= ST.Rule(ERarity::FindOnly).OrderDays, "a find-only kind's gearbox is never in new, only to order");
			// Nothing is ever impossible: every big part can be ordered.
			bool bAllOrder = true, bAllSay = true;
			for (const DeadIronShop::Item& I : C.All())
				if (I.bBig)
				{
					bAllOrder = bAllOrder && I.OrderDays >= 1;
					bool bSays = false;
					for (const std::string& L : C.Details(I)) bSays = bSays || L.rfind("Supply: ", 0) == 0;
					bAllSay = bAllSay && bSays;
				}
			SIMTEST_CHECK(bAllOrder, "every big part comes to order in a day or more");
			SIMTEST_CHECK(bAllSay, "every big part's plate says how easily it is had");
			// Mr Hughes pays on the list, not the premium.
			const DeadIronWorkshop::PartFinish Good;
			SIMTEST_CHECK(DeadIronShop::SellPrice(C, *CG, Good, T) == DeadIronShop::SellPrice(Plain, *Plain.ForPlace("colossus", "gearbox"), Good, T),
				"a scarce part sells to Mr Hughes for what it did before");
			// On an Economy level the premium stays.
			C.Reprice(1.15, 1.0);
			SIMTEST_NEAR(C.ForPlace("colossus", "gearbox")->Price, Plain.ForPlace("colossus", "gearbox")->ListPrice * 1.15 * ST.Rule(ERarity::Rare).Premium, 1.0, "repriced, it keeps its premium");
		}
	}

	SIMTEST_SECTION("The three-way verdict");
	{
		const VerdictTuning T;
		// A rotten rare wreck with a sound gearbox, and one of the team's trucks of its kind wanting a gearbox.
		VerdictInput Rotten;
		Rotten.Parts.push_back(Part("engine", "Engine", 336, 6000, true, Grade::FullRestoration, true, true));
		Rotten.Parts.push_back(Part("gearbox", "Gearbox", 160, 3000, true, Grade::CleanUp, true, true));
		Rotten.Parts.back().NeededBy = "your Colossus";
		Rotten.Parts.push_back(Part("cab", "Cab", 300, 4000, true, Grade::FullRestoration, true, true));
		Rotten.Parts.push_back(Part("doorL", "Driver's door", 30, 600, true, Grade::Rebuild, true, true));
		Rotten.Parts.push_back(Part("bonnet", "Bonnet", 40, 500, false, Grade::DoNothing, true, true));
		VerdictPart Gone = Part("axle1", "Rear axle", 280, 2500, false, Grade::DoNothing, true, true);
		Gone.bMissing = true;
		Rotten.Parts.push_back(Gone);
		Rotten.Restored = 9000;
		Rotten.AsFound = 700;
		Rotten.Kg = 9000;
		const Verdict V = Judge(Rotten, T);
		SIMTEST_CHECK(V.Advice == EChoice::Break, "a rotten rare wreck with a sound gearbox one of your trucks wants: break it");
		SIMTEST_CHECK(V.Kept.size() == 1 && V.Kept[0].Label == "Gearbox" && V.Kept[0].For == "your Colossus", "keep its gearbox, for your Colossus");
		SIMTEST_CHECK(V.HardToGet.size() == 3, "the engine, the cab and the missing axle are hard to get");
		SIMTEST_CHECK(V.Shell == int(std::lround((9000 - 160) * T.ScrapPerKg)), "the shell goes for scrap by weight, less what is kept");
		const std::vector<std::string> L = Lines(V);
		SIMTEST_CHECK(L.size() == 4 && L[0].rfind("Restore it:", 0) == 0 && L[1].rfind("Break it for parts:", 0) == 0 && L[2].rfind("Sell it as found:", 0) == 0 && L[3] == "Advice: break it for parts. You choose.",
			"the clipboard says all three, then the advice");
		for (const std::string& Li : L) std::printf("    %s\n", Li.c_str());

		// A tidy common one: restore it.
		VerdictInput Tidy;
		Tidy.Parts.push_back(Part("engine", "Engine", 467, 2500, true, Grade::CleanUp, true, false));
		Tidy.Parts.push_back(Part("gearbox", "Gearbox", 160, 900, true, Grade::Repair, true, false));
		Tidy.Parts.push_back(Part("cab", "Cab", 300, 1500, true, Grade::CleanUp, true, false));
		Tidy.Parts.push_back(Part("doorL", "Driver's door", 30, 200, false, Grade::DoNothing, true, false));
		Tidy.Restored = 5000;
		Tidy.AsFound = 1100;
		Tidy.Kg = 7000;
		const Verdict W = Judge(Tidy, T);
		SIMTEST_CHECK(W.Advice == EChoice::Restore && W.HardToGet.empty(), "a tidy common truck: restore it, nothing hard to get");
		SIMTEST_CHECK(W.RestoreNet > W.SellNet && W.RestoreNet > W.BreakNet, "restoring it leaves the team most");

		// Junk with a buyer who'll pay well: sell it.
		VerdictInput Junk;
		Junk.Parts.push_back(Part("engine", "Engine", 191, 900, true, Grade::FullRestoration, true, false));
		Junk.Parts.push_back(Part("gearbox", "Gearbox", 45, 300, true, Grade::FullRestoration, true, false));
		Junk.Restored = 1500;
		Junk.AsFound = 400;
		Junk.Kg = 1500;
		const Verdict J = Judge(Junk, T);
		SIMTEST_CHECK(J.Advice == EChoice::Sell && J.Kept.empty(), "past saving, nothing worth keeping: sell it as found");

		// Close calls go to restoring.
		VerdictInput Close = Tidy;
		Close.AsFound = W.RestoreNet + W.RestoreNet / 20;
		SIMTEST_CHECK(Judge(Close, T).Advice == EChoice::Restore, "a sale only a little better than restoring still advises restoring");
		SIMTEST_CHECK(ShortWords(V) == "best: break it for parts", "the CB's short words");

		VerdictTuning R;
		R.Read(File);
		SIMTEST_CHECK(R.Keep == 2 && R.Work[4] == 1.0 && R.RestoredBy > 0, "scarcity.json has the verdict's numbers");
	}

	SIMTEST_SECTION("Stores");
	{
		std::vector<StoredPart> Stores;
		StoredPart A;
		A.Tag.Kind = "colossus";
		A.Tag.Place = "gearbox";
		A.Tag.From = "Truck_3";
		A.Tag.bFromWreck = true;
		A.Label = "Gearbox";
		A.G = Grade::Repair;
		Stores.push_back(A);
		A.G = Grade::CleanUp;
		Stores.push_back(A);
		StoredPart B;
		B.Tag.Kind = "ranger";
		B.Tag.Place = "doorL";
		B.Label = "Driver's door";
		B.G = Grade::Rebuild;
		Stores.push_back(B);
		std::vector<StoresTruck> Fleet = {{"Truck_1", "colossus", "Colossus", {"gearbox", "doorR"}}, {"Truck_2", "colossus", "Colossus", {"gearbox"}}, {"Truck_4", "ranger", "Ranger", {}}};
		const Held H = HeldOf(Stores, "colossus", "gearbox");
		SIMTEST_CHECK(H.Count == 2 && H.Best == Grade::CleanUp, "two Colossus gearboxes in stores, the best Clean up");
		SIMTEST_CHECK(HeldOf(Stores, "ranger", "gearbox").Count == 0, "no Ranger gearbox");
		SIMTEST_CHECK(WantedWords(WantedBy(Fleet, "colossus", "gearbox")) == "your Colossus (2)", "both Colossi want a gearbox");
		SIMTEST_CHECK(WantedBy(Fleet, "ranger", "doorL").empty(), "the Ranger wants nothing");
		const std::vector<std::string> Book = BookLines(Stores, Fleet, "colossus", "gearbox");
		SIMTEST_CHECK(Book.size() == 2 && Book[0] == "In your stores: 2, the best Clean up" && Book[1] == "Wanted by: your Colossus (2)", "the book's lines for the Colossus's gearbox");
		SIMTEST_CHECK(BookLines(Stores, Fleet, "ranger", "gearbox") == std::vector<std::string>{"In your stores: none"}, "and for one not held nor wanted");
		const std::vector<std::string> Sum = Summary(Stores, Fleet, {{"colossus", "Colossus"}, {"ranger", "Ranger"}});
		SIMTEST_CHECK(Sum.size() == 2 && Sum[0] == "Colossus gearbox: 2 (Clean up the best), wanted by your Colossus (2)" && Sum[1] == "Ranger driver's door: 1 (Rebuild)", "the stores page, wanted first");
		SIMTEST_CHECK(TagWords(Stores[0], "Colossus") == "Colossus gearbox, Repair, off a wreck", "a stored part's tag");

		LyingPart P;
		P.Kind = "colossus";
		P.Place = "gearbox";
		P.X = 1234.5;
		P.Y = -20.25;
		P.Z = 11;
		P.Yaw = 90;
		P.Rust = 0.4;
		P.Grime = 0.2;
		P.Holes = 0.01;
		P.Bend = 0.1;
		P.Wear = 0.35;
		P.Tag = A.Tag;
		P.Tag.FromKind = "colossus";
		P.Tag.Fate = EFate::Original;
		P.Tag.bWorked = true;
		LyingPart Back;
		SIMTEST_CHECK(Back.Load(P.Save()) && Back == P, "a stored part lying in the yard is saved and read back, tag and all");
		LyingPart NoTag = P;
		NoTag.Tag = PartTag();
		SIMTEST_CHECK(Back.Load(NoTag.Save()) && Back == NoTag, "one with no tag too");
		SIMTEST_CHECK(!Back.Load("ask 1 a b c"), "another line isn't one");
	}

	SIMTEST_SECTION("Wants on the CB");
	{
		WantsTuning T;
		T.Read(File);
		SIMTEST_CHECK(T.Callers.size() >= 3 && T.Hold > 0, "scarcity.json has the wants' numbers");
		const std::vector<WantablePart> Parts = {{"colossus", "Colossus", "gearbox", "Gearbox", 4200}, {"colossus", "Colossus", "engine", "Engine", 8400}, {"drover", "Drover", "axle0", "Front axle", 2900}};
		int Seen = 0, Days = 0;
		std::set<int> Ids;
		bool bSame = true, bPays = true, bOpen = true;
		for (int D = 0; D < 120; ++D)
		{
			const std::vector<YardWant> W = YardWants(77, D, Parts, {}, T);
			bSame = bSame && W == YardWants(77, D, Parts, {}, T);
			Days += !W.empty();
			for (const YardWant& Y : W)
			{
				Ids.insert(Y.Id);
				bOpen = bOpen && Y.From <= D && D < Y.Until && Y.Until - Y.From == T.Open;
				// More than Mr Hughes's scrap money (15% of the list), less than a new one.
				const WantablePart* P = nullptr;
				for (const WantablePart& Q : Parts)
					if (Q.Place == Y.Place) P = &Q;
				bPays = bPays && P && Y.Pay > P->New * 0.15 && Y.Pay < P->New;
			}
			Seen += int(W.size());
		}
		std::printf("  over 120 days: %zu wants, open on %d days\n", Ids.size(), Days);
		SIMTEST_CHECK(bSame, "the same seed and day give the same wants (every machine, after a load)");
		SIMTEST_CHECK(Ids.size() > 20 && Days > 90, "yards call with wants most of the time");
		SIMTEST_CHECK(bOpen, "a want is open its days and no others");
		SIMTEST_CHECK(bPays, "a want pays more than Mr Hughes and less than new");
		SIMTEST_CHECK(YardWants(78, 30, Parts, {}, T) != YardWants(77, 30, Parts, {}, T) || YardWants(78, 31, Parts, {}, T) != YardWants(77, 31, Parts, {}, T), "another game's seed, other wants");
		const std::vector<YardWant> Today = YardWants(77, 40, Parts, {}, T);
		if (!Today.empty())
		{
			std::set<int> Filled = {Today[0].Id};
			const std::vector<YardWant> After = YardWants(77, 40, Parts, Filled, T);
			SIMTEST_CHECK(After.size() + 1 == Today.size(), "a filled want is gone");
			const YardWant& Y = Today[0];
			SIMTEST_CHECK(Fills(Y, Y.Kind, Y.Place, Grade::DoNothing) && !Fills(Y, Y.Kind, Y.Place, Grade::Rebuild) && !Fills(Y, "ranger", Y.Place, Grade::DoNothing), "only its kind and place, good enough, fills it");
			std::printf("  e.g. %s\n", Y.Words().c_str());
			YardWant Again;
			SIMTEST_CHECK(Again.Load(Y.Save()) && Again == Y && Again.Label == Y.Label && Again.KindTitle == Y.KindTitle, "a want goes over the network and reads back");
		}
		SIMTEST_CHECK(YardWants(77, 40, {}, {}, T).empty(), "no wants for a team that knows no kinds");

		// Listening out.
		const Ask Common = MakeAsk(1, Parts[0], ERarity::Common, 10, 77, T);
		const Ask Rare = MakeAsk(2, Parts[0], ERarity::Rare, 10, 77, T);
		const Ask Find = MakeAsk(3, Parts[0], ERarity::FindOnly, 10, 77, T);
		SIMTEST_CHECK(Common.FoundDay > 10 && Rare.FoundDay > Common.FoundDay - 1 && Find.FoundDay >= Rare.FoundDay, "rarer parts take longer to find");
		SIMTEST_CHECK(Rare.Price == int(std::lround(4200 * T.Offer)), "offered at a share of its scarce price");
		SIMTEST_CHECK(!Rare.Held(Rare.FoundDay - 1, T) && Rare.Held(Rare.FoundDay, T) && Rare.Lapsed(Rare.FoundDay + T.Hold, T), "held for its days once found, then lapsed");
		Ask Back;
		SIMTEST_CHECK(Back.Load(Rare.Save()) && Back == Rare, "an ask is saved and read back");
		std::printf("  e.g. %s\n", Rare.FoundWords(T).c_str());
		(void)Seen;
	}

	return SimTest::Finish("restore_break_test");
}

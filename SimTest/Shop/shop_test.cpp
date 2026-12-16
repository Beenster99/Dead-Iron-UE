// The Shed Shop's catalogue (Source/DeadIron/Sim/Shop, Data/Shop). Docs/Shop.md.
#include "simtest.h"

#include "Shop/Catalogue.h"
#include "Shop/Supplies.h"
#include "Shop/Trade.h"
#include "Vehicle/SimJson.h"
#include "Shop/Aim.h"
#include "Workshop/Finish.h"
#include "Workshop/PartsRegister.h"

#include <cctype>
#include <cstdio>
#include <fstream>
#include <set>
#include <string>

using namespace DeadIronShop;

static bool FileThere(const std::string& Path)
{
	if (FILE* F = std::fopen(Path.c_str(), "rb"))
	{
		std::fclose(F);
		return true;
	}
	return false;
}

int main()
{
	Catalogue C;
	SIMTEST_SECTION("The real catalogue");
	{
		std::string Err;
		const bool bOk = C.BuildFromFiles("Data", &Err);
		if (!bOk) std::printf("    %s\n", Err.c_str());
		SIMTEST_CHECK(bOk, "it builds from Data/Shop, Data/Vehicles and Data/Kit");
		SIMTEST_CHECK(C.Kinds().size() >= 10, "every kind of vehicle is in it");
		SIMTEST_CHECK(!C.Kinds().empty() && C.Kinds()[0].first == "ranger", "the Ranger first");
		// (Data/V3/pilot.json "only": the Surveyor III replaced the Surveyor, so the book names it so.)
		bool bIII = false, bOld = false;
		for (const auto& K : C.Kinds()) bIII = bIII || (K.first == "surveyor" && K.second == "Carrick Surveyor III"), bOld = bOld || K.second == "Surveyor";
		for (const Item& I : C.All())
			for (const std::string& F : I.FitsKinds) bOld = bOld || F == "Surveyor";
		SIMTEST_CHECK(bIII && !bOld, "the Surveyor is the Carrick Surveyor III everywhere in the book");
	}

	SIMTEST_SECTION("Every part of every vehicle");
	{
		int Places = 0, Missing = 0;
		for (const auto& Kind : C.Kinds())
		{
			DeadIronWorkshop::Register R;
			std::string Err;
			if (!R.LoadFile("Data/Vehicles/" + Kind.first + "/vehicle.json", &Err))
			{
				std::printf("    %s: %s\n", Kind.first.c_str(), Err.c_str());
				++Missing;
				continue;
			}
			for (const DeadIronWorkshop::Place& P : R.Places)
			{
				++Places;
				const Item* I = C.ForPlace(Kind.first, P.Id);
				if (!I || !I->bSold)
				{
					std::printf("    %s's %s is not for sale\n", Kind.first.c_str(), P.Id.c_str());
					++Missing;
				}
			}
		}
		SIMTEST_CHECK(Places >= 264, "the workshop's register has its 264 places or more");
		SIMTEST_CHECK(Missing == 0, "every place a part comes off has a part for sale");

		std::set<std::string> Skus, Numbers;
		bool bUnique = true, bModels = true, bWeights = true, bPrices = true, bNames = true, bGroups = true;
		int Parts = 0, Running = 0;
		for (const Item& I : C.All())
		{
			// (A vehicle upgrade has one part number on every vehicle it is made for: a number per kind.)
			bUnique = bUnique && Skus.insert(I.Sku).second && Numbers.insert(I.Number + (I.Aisle == EAisle::Upgrades ? "@" + I.Kind : std::string())).second;
			bWeights = bWeights && I.Kg > 0;
			bPrices = bPrices && I.Price >= 1;
			bNames = bNames && !I.Name.empty() && !I.Number.empty();
			if (I.Aisle != EAisle::Parts) continue;
			++Parts;
			Running += I.bSold ? 0 : 1;
			bGroups = bGroups && !I.Group.empty();
			if (!FileThere("Data/" + I.Model))
			{
				std::printf("    %s has no model at Data/%s\n", I.Sku.c_str(), I.Model.c_str());
				bModels = false;
			}
		}
		SIMTEST_CHECK(bUnique, "no two share an id or a part number");
		SIMTEST_CHECK(bNames, "each has a name and a number");
		SIMTEST_CHECK(bWeights, "each has a weight");
		SIMTEST_CHECK(bPrices, "each has a price of a pound or more");
		SIMTEST_CHECK(bModels, "each part has its model on disk");
		SIMTEST_CHECK(bGroups, "each part is in a group");
		SIMTEST_CHECK(Running > 0 && Running < Parts, "running gear is listed but not sold yet");
	}

	SIMTEST_SECTION("What a part says of itself");
	{
		const Item* Door = C.Find("ranger/doorL");
		SIMTEST_CHECK(Door != nullptr, "the Ranger's driver's door is there");
		if (Door)
		{
			SIMTEST_CHECK(Door->Side == 0 && Door->Group == "doors", "her left side, with the doors and glass");
			SIMTEST_CHECK(Door->bTwoHands && !Door->bCrane, "28 kg: both hands, no crane");
			SIMTEST_CHECK(!Door->Paints.empty() && !Door->Bare.empty(), "it takes paint, and has glass and canvas that don't");
			SIMTEST_CHECK(Door->Price == 34, "by weight: 28 kg at 1.20 a kilo");
			const std::vector<std::string> D = C.Details(*Door);
			bool bFits = false, bHeld = false, bOn = false;
			for (const std::string& L : D)
			{
				bFits = bFits || L.find("Fits: Ranger, its left side") == 0;
				bHeld = bHeld || L.find("Held by:") == 0;
				bOn = bOn || L.find("Hangs on:") == 0;
			}
			SIMTEST_CHECK(bFits && bHeld && bOn, "what it fits, how it is held and what it hangs on");
		}
		const Item* Wheel = C.ForPlace("ranger", "wheel3");
		SIMTEST_CHECK(Wheel && Wheel == C.ForPlace("ranger", "wheel0") && Wheel->Places.size() == 4, "her four wheels are one line");
		SIMTEST_CHECK(Wheel && Wheel->bJack && Wheel->Family == "wheel heavy" && Wheel->Price == 96, "a heavy wheel and tyre, 160 scaled to 96");
		const Item* Engine = C.Find("ranger/engine");
		SIMTEST_CHECK(Engine && Engine->bCrane && Engine->bBonnet && Engine->Group == "engine", "the engine wants the crane and the bonnet open");
		const Item* Starter = C.Find("scout/starter");
		const Item* Heavy = C.Find("ranger/starter");
		SIMTEST_CHECK(Starter && Heavy && Starter->Price < Heavy->Price, "a light starter costs less than a heavy one");
		const Item* Axle = C.Find("ranger/axle0");
		SIMTEST_CHECK(Axle && Axle->bSold && Axle->Name == "Front axle" && Axle->Kg == 280 && Axle->bCrane && Axle->Fixings == 8, "an axle is sold: its family's weight, eight nuts, the crane's job");
		const Item* Spring = C.Find("ranger/spring0");
		const Item* Shaft = C.Find("ranger/shaft1");
		SIMTEST_CHECK(Spring && Spring->bSold && Spring->bTwoHands && Spring->Side == 0, "a spring is sold, a two-handed lift, for her left");
		SIMTEST_CHECK(Shaft && Shaft->bSold && Shaft->Name == "Rear propeller shaft" && Shaft->On.size() == 1 && Shaft->On[0] == "Rear axle", "a propeller shaft is sold, and hangs on its axle");
		const Item* OnAxle = C.Find("ranger/wheel");
		SIMTEST_CHECK(OnAxle && OnAxle->On.size() == 1 && OnAxle->On[0] == "Front axle", "a wheel hangs on its axle");
		const Item* Fan = C.Find("ranger/fan");
		SIMTEST_CHECK(Fan && Fan->bSold && Fan->Name == "Cooling fan" && Fan->Kg == 5 && Fan->bBonnet, "her fan is sold, weighed by its family, fitted with her bonnet open");
		const Item* Pump = C.Find("ranger/injection");
		// (The Scout is a petrol engine now, with a carburettor: the Wayfarer's is the light diesel's pump.)
		const Item* Light = C.Find("wayfarer/injection");
		SIMTEST_CHECK(Pump && Pump->bSold && Pump->Name == "Injection pump" && Pump->Kg == 28 && Pump->Price == 336 && Pump->On.size() == 1 && Pump->On[0] == "Engine", "an injection pump: Dead Iron's weight and 60% of its price (1980), bolted to her engine");
		SIMTEST_CHECK(Light && Light->Price < Pump->Price, "a light engine's pump costs less");
		// Spark and glow plugs (Docs/SparkPlugs.md): one line each, a place for every cylinder, in her electrics.
		const Item* Plug = C.Find("scout/plug");
		SIMTEST_CHECK(Plug && Plug->bSold && Plug->Name == "Spark plug" && Plug->Places.size() == 4 && Plug->Group == "electrics" && Plug->bBonnet && !Plug->bTwoHands && Plug->Price >= 1,
			"the Scout's spark plug is sold: one line for her four cylinders, in her electrics, fitted with her bonnet open");
		const Item* Glow = C.Find("ranger/glow");
		const Item* Glow8 = C.Find("colossus/glow");
		SIMTEST_CHECK(Glow && Glow->bSold && Glow->Name == "Glow plug" && Glow->Places.size() == 6 && Glow8 && Glow8->Places.size() == 8, "a diesel's glow plug: six places on the Ranger, eight on the Colossus");
		// (The Scout's glow plugs and injection pump are her diesel conversion's, extras: Docs/DieselConversion.md.)
		const Item* SGlow = C.Find("scout/glow");
		const Item* SPump = C.Find("scout/injection");
		SIMTEST_CHECK(!C.Find("ranger/plug") && (!SGlow || SGlow->bAddon), "no spark plugs on a diesel; the petrol Scout's glow plugs only for her diesel conversion");
		SIMTEST_CHECK(C.Find("scout/carburettor") && !C.Find("scout/carburettor")->bAddon && (!SPump || SPump->bAddon), "the Scout has a carburettor; an injection pump only for her conversion");
		// Oil changes and coolant flushes (Docs/Fix.md): a sump plug for every engine, in her engine's group, no
		// bonnet wanted; the drain tub and the waste drum on the kit aisle.
		for (const char* K : {"ranger", "surveyor", "carrier", "drover", "colossus", "scout", "wayfarer"})
		{
			const Item* Sp = C.Find(std::string(K) + "/sumpPlug");
			SIMTEST_CHECK(Sp && Sp->bSold && Sp->Name == "Sump plug" && Sp->Group == "engine" && !Sp->bBonnet && Sp->Price >= 1, (std::string(K) + "'s sump plug is sold, in her engine's group").c_str());
		}
		const Item* Tub = C.Find("kit/drainTub");
		const Item* Drum = C.Find("kit/wasteDrum");
		SIMTEST_CHECK(Tub && Tub->bSold && Tub->Price >= 1 && Drum && Drum->bSold && Drum->Price > Tub->Price, "the drain tub and the waste drum are sold, the drum dearer");
		const Item* Dynamo = C.Find("ranger/charging");
		const Item* Alternator = C.Find("drover/charging");
		SIMTEST_CHECK(Dynamo && Dynamo->Name == "Dynamo" && Alternator && Alternator->Name == "Alternator" && Alternator->Kg == 7, "a dynamo on one kind, an alternator on another");
		SIMTEST_CHECK(C.Find("ranger/fuelPump") && C.Find("ranger/fuelFilter") && C.Find("ranger/fuelFilter")->Price == 7, "her lift pump and her fuel filter (seven pounds)");
		const Item* Filler = C.Find("use/filler");
		SIMTEST_CHECK(Filler && !Filler->bSold, "body filler is shown, not sold yet");
		SIMTEST_CHECK(Heavy && C.Price(*Heavy, EGrade::Recon) < Heavy->Price && C.Price(*Heavy, EGrade::Used) < C.Price(*Heavy, EGrade::Recon), "reconditioned costs less than new, used less again");
	}

	SIMTEST_SECTION("Kit and consumables");
	{
		SIMTEST_CHECK(C.Find("kit/spanner") && C.Find("kit/plank") && C.Find("kit/booster"), "tools, recovery kit and equipment are on the Kit aisle");
		SIMTEST_CHECK(!C.Find("kit/jerry"), "a jerry can is sold full, as diesel");
		// The engine crane (the person, 10 Dec: "add it to the kit section"): on the Kit aisle, sold, stood
		// by the shed's order sheet offer "crane", at the order sheet's own price.
		{
			const Item* Crane = C.Find("kit/engineCrane");
			SIMTEST_CHECK(Crane && Crane->Aisle == EAisle::Kit && Crane->bSold && Crane->Stands == "crane" && Crane->Group == "machines", "the engine crane is sold on the Kit aisle, under Workshop machines");
			DeadIronSim::Json Con;
			const bool bRead = DeadIronSim::Json::ParseFile("Data/Contracts/prices.json", Con);
			const DeadIronSim::Json* Kinds = bRead ? Con.Get("kinds") : nullptr;
			SIMTEST_CHECK(Crane && Kinds && int(Kinds->Num("crane", -1)) == Crane->ListPrice, "the crane costs the same on the Kit aisle as on the shed's order sheet");
		}
		const Item* Diesel = C.Find("use/diesel");
		SIMTEST_CHECK(Diesel && Diesel->KitId == "jerry" && Diesel->Amount == 20, "diesel comes as a 20 litre jerry can");
		int Paints = 0, Coats = 0;
		bool bNamed = true;
		for (const Item& I : C.All())
		{
			if (I.Colour >= 0)
			{
				++Paints;
				std::string Want = std::string("Paint, ") + DeadIronWorkshop::Palette::Name(I.Colour);
				for (char& Ch : Want) Ch = static_cast<char>(std::tolower(static_cast<unsigned char>(Ch)));
				std::string Have = I.Name;
				for (char& Ch : Have) Ch = static_cast<char>(std::tolower(static_cast<unsigned char>(Ch)));
				bNamed = bNamed && Have == Want;
			}
			if (!I.Coat.empty())
			{
				++Coats;
				bool bKnown = false;
				for (int K = 0; K < DeadIronWorkshop::Palette::CoatCount; ++K) bKnown = bKnown || I.Coat == DeadIronWorkshop::Palette::Coat(K);
				bNamed = bNamed && bKnown;
			}
		}
		SIMTEST_CHECK(Paints == DeadIronWorkshop::Palette::Count, "a tin of paint for every colour the spray gun has");
		SIMTEST_CHECK(Coats == DeadIronWorkshop::Palette::CoatCount, "a tin of every top coat");
		SIMTEST_CHECK(bNamed, "named as the workshop names them");
		SIMTEST_CHECK(!C.Find("use/grit") && !C.Find("use/primer"), "no grit or primer sold (both endless: the person 2026-11-30 and 2026-12-16)");
	}

	SIMTEST_SECTION("The page's lists");
	{
		const std::vector<Group> G = C.Groups(EAisle::Parts, "ranger");
		int Sum = 0;
		for (const Group& E : G) Sum += E.Count;
		Filter F;
		F.Kind = "ranger";
		SIMTEST_CHECK(G.size() >= 6 && Sum == static_cast<int>(C.List(F).size()), "the Ranger's groups hold all her parts, none twice");
		F.Group = "doors";
		F.Side = 0;
		bool bLeft = true;
		for (const Item* I : C.List(F)) bLeft = bLeft && I->Side == 0 && I->Group == "doors";
		SIMTEST_CHECK(!C.List(F).empty() && bLeft, "filtered to the left side's doors and glass");
		Filter S;
		S.Kind = "ranger";
		S.Sort = ESort::Cheapest;
		std::vector<const Item*> L = C.List(S);
		bool bUp = true;
		for (size_t K = 1; K < L.size(); ++K) bUp = bUp && L[K - 1]->Price <= L[K]->Price;
		S.Sort = ESort::Lightest;
		L = C.List(S);
		for (size_t K = 1; K < L.size(); ++K) bUp = bUp && L[K - 1]->Kg <= L[K]->Kg;
		SIMTEST_CHECK(bUp, "cheapest first, and lightest first");
		Filter Q;
		Q.Search = "scout radiator";
		// (and the Scout's auxiliary radiator upgrade, since each vehicle has its own upgrade lines)
		SIMTEST_CHECK(!C.List(Q).empty() && C.List(Q)[0]->Sku == "scout/radiator" && C.List(Q).size() <= 2, "a search for scout radiator finds it first");
		Q.Search = "diesel";
		SIMTEST_CHECK(C.List(Q).size() >= 2, "a search looks along every aisle");
		Q.Search = "RG-001";
		SIMTEST_CHECK(C.List(Q).size() == 1, "a part number finds its part");
		SIMTEST_CHECK(C.Groups(EAisle::Kit).size() == 4, "the kit aisle's four groups");
	}

	SIMTEST_SECTION("Vehicle upgrades: a line for each vehicle it fits, under one number (Docs/VehicleUpgrades.md)");
	{
		const Item* H = C.Find("upgrade/helperSprings");
		SIMTEST_CHECK(H && H->Aisle == EAisle::Upgrades && H->bSold && H->Price == 140 && H->Places.size() == 1 && H->Places[0] == "upg_helperSprings", "helper springs are sold, 140 pounds, for their place");
		SIMTEST_CHECK(H && H->FitsKinds.size() >= 6 && H->Kind == "ranger" && C.Find("upgrade/helperSprings/ranger") == H, "the old id finds the Ranger's line, made for the other wheeled trucks too");
		SIMTEST_CHECK(!C.Find("ranger/upg_helperSprings") && !C.Find("scout/upg_helperSprings"), "and not again in each vehicle's own parts chapter");
		// (15 Dec 2026, the person: "Shouldn't we have a selection of upgrades per vehicle?") The Scout's own line:
		// its model, its name on the plate, the same part number.
		const Item* HS = C.Find("upgrade/helperSprings/scout");
		SIMTEST_CHECK(H && HS && HS != H && HS->Kind == "scout" && HS->KindName == "Lochaber Scout" && HS->Number == H->Number && HS->Model.rfind("Vehicles/scout/", 0) == 0,
			"the Scout has its own helper springs line, with its own model, under the same number");
		SIMTEST_CHECK(C.ForPlace("scout", "upg_helperSprings") == HS && C.ForPlace("ranger", "upg_helperSprings") == H, "a loose one is known from its place, as that kind's");
		bool bFits = false, bPaint = false, bAlso = false, bHer = false;
		for (const std::string& L : C.Details(*H))
		{
			bFits = bFits || L.rfind("Fits: Ranger", 0) == 0, bPaint = bPaint || L.rfind("Takes paint", 0) == 0, bAlso = bAlso || L.rfind("Also made for: ", 0) == 0;
			bHer = bHer || (" " + L + " ").find(" her ") != std::string::npos;
		}
		SIMTEST_CHECK(bFits && bPaint && bAlso, "the book says what it fits, what else it is made for and that it takes paint");
		SIMTEST_CHECK(!bHer, "a vehicle is \"it\" in the book, never \"her\"");
		// Only what fits a vehicle is listed for it.
		Filter Up;
		Up.Aisle = EAisle::Upgrades;
		Up.Kinds = {"scout"};
		bool bScoutOnly = true, bSprings = false;
		for (const Item* I : C.List(Up)) bScoutOnly = bScoutOnly && I->Kind == "scout", bSprings = bSprings || I == HS;
		SIMTEST_CHECK(bScoutOnly && bSprings, "the Scout's upgrades are the Scout's lines only");
		bool bTilt = false;
		for (const Item* I : C.List(Up)) bTilt = bTilt || I->Upgrade == "canvasTilt";
		SIMTEST_CHECK(!bTilt, "and not the Ranger's canvas tilt");
		SIMTEST_CHECK(C.Price(*H, EGrade::Used) == H->Price, "only comes new");
		Line L{"upgrade/helperSprings", 1, EGrade::New, ""};
		SIMTEST_CHECK(C.CanOrder({L}, 139) == ERefusal::CantAfford && C.CanOrder({L}, 140) == ERefusal::None && C.PlaceOf(L) == "upg_helperSprings", "ordered from the purse like a part");
		// V6: sold from a contract tier (upgrades.json `tier`).
		const Item* A = C.Find("upgrade/twinBoom");
		SIMTEST_CHECK(H && H->Tier == 1 && TierWhy(*H, 1).empty(), "helper springs are on sale from the start");
		SIMTEST_CHECK(A && A->Tier == 5 && !TierWhy(*A, 4).empty() && TierWhy(*A, 5).empty(), "the twin wrecker booms only once tier 5 is open, and the book says why");
		bool bTierLine = false;
		if (A)
			for (const std::string& D : C.Details(*A)) bTierLine = bTierLine || D.find("tier 5") != std::string::npos;
		SIMTEST_CHECK(bTierLine, "its details say when it comes on sale");
	}

	SIMTEST_SECTION("The engine crane is on the Kit chapter's first page (0.17.0: it was on the second, and Next page looked greyed out)");
	{
		const int PerPage = 32;   // the book's own (Shop/SDIShopBook.h LinesPerPage)
		Filter F;
		F.Aisle = EAisle::Kit;
		const std::vector<const Item*> L = C.List(F);
		std::vector<int> InChapter;
		const std::vector<int> Sheets = Catalogue::Sheets(L, true, PerPage, &InChapter);
		SIMTEST_CHECK(!L.empty() && L.front()->Sku == "kit/engineCrane", "the engine crane is the Kit chapter's first line, under Workshop machines");
		SIMTEST_CHECK(!Sheets.empty() && Sheets.front() == 0 && InChapter.size() == Sheets.size() && InChapter.front() == 0, "its sheets start at the top");
		const std::vector<Group> G = C.Groups(EAisle::Kit);
		SIMTEST_CHECK(G.size() == 4 && G.front().Id == "machines" && G.back().Id == "tool", "the kit's sections: workshop machines first, the hand tools every player carries last");
		bool bSoldFirst = true, bSeenUnsold = false;
		for (const Item* I : L)
		{
			if (!I->bSold) bSeenUnsold = true;
			else if (bSeenUnsold) bSoldFirst = false;
		}
		SIMTEST_CHECK(bSoldFirst, "what can be bought comes before what is \"not yet\" sold");
		// Every line on one sheet or another, no sheet over the page (a section's heading takes a line).
		int Shown = 0;
		bool bFits = true;
		for (size_t K = 0; K < Sheets.size(); ++K)
		{
			const int From = Sheets[K], To = K + 1 < Sheets.size() ? Sheets[K + 1] : static_cast<int>(L.size());
			int Lines = 0;
			for (int J = From; J < To; ++J) Lines += 1 + ((J == From || L[J]->Group != L[J - 1]->Group) ? 1 : 0);
			bFits = bFits && To > From && Lines <= PerPage;
			Shown += To - From;
		}
		SIMTEST_CHECK(Shown == static_cast<int>(L.size()) && bFits, "every kit line is on a sheet, and none runs over its page");
		SIMTEST_CHECK(static_cast<int>(Sheets.size()) == C.PageOf(EAisle::Consumables, "", "", PerPage) - C.PageOf(EAisle::Kit, "", "", PerPage),
			"the kit takes as many sheets as the contents give it pages");
		Filter Q;
		Q.Search = "engine hoist";
		const std::vector<const Item*> Found = C.List(Q);
		SIMTEST_CHECK(!Found.empty() && Found.front()->Sku == "kit/engineCrane", "the index finds it as an engine hoist too");
	}

	SIMTEST_SECTION("The book's contents and its drop-downs");
	{
		const int PerPage = 30;
		const std::vector<Chapter> Book = C.Contents(PerPage);
		SIMTEST_CHECK(Book.size() == C.Kinds().size() + 2 && Book.front().Kind == "ranger", "a chapter for every vehicle, the Ranger first, then the kit and the consumables");
		SIMTEST_CHECK(Book[C.Kinds().size()].Aisle == EAisle::Kit, "no chapter of upgrades on its own: the kit after the vehicles'");
		int Lines = 0, Last = 1;
		bool bPages = true, bNamed = true;
		std::set<std::string> RangerSections;
		for (const Chapter& Ch : Book)
		{
			Lines += Ch.Count;
			bNamed = bNamed && !Ch.Name.empty() && Ch.Count > 0;
			bPages = bPages && Ch.Page > Last;
			Last = Ch.Page;
			for (const Section& S : Ch.Sections)
			{
				bPages = bPages && S.Page >= Last && S.Count > 0;
				Last = S.Page;
				if (Ch.Kind == "ranger" && S.Kind.empty()) RangerSections.insert(S.Id);
			}
		}
		SIMTEST_CHECK(bNamed && Lines == static_cast<int>(C.All().size()), "the chapters hold every line in the book, none twice");
		SIMTEST_CHECK(bPages, "every chapter starts a new page after the contents, and her sections follow in order");
		SIMTEST_CHECK(RangerSections.count("engine") && RangerSections.count("drivetrain") && RangerSections.count("suspension") && RangerSections.count("chassis") && RangerSections.count("electrics"),
			"her chapter has an engine, a drivetrain, a suspension, a chassis and an electrical section");
		SIMTEST_CHECK(C.Find("ranger/gearbox")->Group == "drivetrain" && C.Find("ranger/axle0") && C.Find("ranger/axle0")->Group == "drivetrain" && C.Find("ranger/bumper")->Group == "chassis",
			"gearbox and axles are drivetrain, the bumper is chassis");
		SIMTEST_CHECK(C.PageOf(EAisle::Parts, "ranger", "", PerPage) == 2 && C.PageOf(EAisle::Parts, "ranger", "drivetrain", PerPage) >= 2 && C.PageOf(EAisle::Parts, "ranger", "body", PerPage) >= 3 && C.PageOf(EAisle::Parts, "nonsense", "", PerPage) == 0,
			"the Ranger's chapter opens on page 2, and a section's page can be looked up");
		// (15 Dec 2026) Each vehicle's upgrades close its own chapter, on a page of their own after its parts.
		{
			bool bLast = true, bOwnPage = true;
			int WithUps = 0;
			for (size_t K = 0; K < Book.size(); ++K)
			{
				const Chapter& Ch = Book[K];
				for (size_t N = 0; N < Ch.Sections.size(); ++N)
				{
					const Section& S = Ch.Sections[N];
					if (S.Kind.empty()) continue;
					++WithUps;
					bLast = bLast && N + 1 == Ch.Sections.size() && S.Kind == Ch.Kind && S.Id.empty() && S.Count > 0;
					bOwnPage = bOwnPage && C.PageOf(EAisle::Upgrades, S.Kind, "", PerPage) == S.Page && (N == 0 || S.Page > Ch.Sections[N - 1].Page)
						&& (K + 1 == Book.size() || Book[K + 1].Page > S.Page);
				}
			}
			SIMTEST_CHECK(WithUps >= 8 && bLast, "every truck's chapter ends with the upgrades that fit it");
			SIMTEST_CHECK(bOwnPage, "they start a page of their own after its parts, and the page can be looked up");
		}
		// The list is bound as the contents say: a vehicle at a time, her sections in order.
		Filter All;
		std::vector<const Item*> L = C.List(All);
		bool bBound = true;
		std::set<std::string> Done;
		for (size_t K = 1; K < L.size(); ++K)
		{
			const std::string Was = L[K - 1]->Kind + "/" + L[K - 1]->Group, Is = L[K]->Kind + "/" + L[K]->Group;
			if (Was == Is) continue;
			bBound = bBound && !Done.count(Is);
			Done.insert(Was);
		}
		SIMTEST_CHECK(bBound, "no section of the parts list is split in two");
		// Several ticked at once.
		Filter M;
		M.Kinds = {"ranger", "scout"};
		M.Groups = {"suspension", "wheels"};
		bool bOnly = true;
		std::set<std::string> SeenKinds, SeenGroups;
		for (const Item* I : C.List(M))
		{
			bOnly = bOnly && (I->Kind == "ranger" || I->Kind == "scout") && (I->Group == "suspension" || I->Group == "wheels");
			SeenKinds.insert(I->Kind);
			SeenGroups.insert(I->Group);
		}
		SIMTEST_CHECK(bOnly && SeenKinds.size() == 2 && SeenGroups.size() == 2, "two vehicles and two sections ticked list just those");
	}

	SIMTEST_SECTION("The basket");
	{
		std::vector<Line> B;
		SIMTEST_CHECK(C.CanOrder(B, 1000) == ERefusal::Empty, "an empty basket orders nothing");
		B.push_back({"ranger/doorL", 2, EGrade::New});
		B.push_back({"use/diesel", 3, EGrade::New});
		SIMTEST_CHECK(C.Total(B) == 2 * 34 + 3 * 5, "two doors and three cans of diesel add up");
		SIMTEST_CHECK(C.CanOrder(B, 83) == ERefusal::None && C.CanOrder(B, 82) == ERefusal::CantAfford, "to the pound: 83 buys it, 82 doesn't");
		SIMTEST_CHECK(C.RefundFor(B[0]) + C.RefundFor(B[1]) == C.Total(B), "put back, all of it comes back");
		B.push_back({"use/filler", 1, EGrade::New});
		SIMTEST_CHECK(C.CanOrder(B, 100000) == ERefusal::NotSold, "what isn't sold yet can't be ordered");
		B.back() = {"ranger/nothing", 1, EGrade::New};
		SIMTEST_CHECK(C.CanOrder(B, 100000) == ERefusal::NoSuchItem, "nor what isn't in the book");
		B.back() = {"ranger/roof", 0, EGrade::New};
		SIMTEST_CHECK(C.CanOrder(B, 100000) == ERefusal::BadCount, "nor none of a thing");
		// A road wheel is one line for four places: the order says which.
		std::vector<Line> W = {{"ranger/wheel", 1, EGrade::New, "wheel2"}};
		SIMTEST_CHECK(C.CanOrder(W, 100000) == ERefusal::None && C.PlaceOf(W[0]) == "wheel2", "a wheel is ordered for the corner it goes on");
		W[0].Place = "";
		SIMTEST_CHECK(C.PlaceOf(W[0]) == "wheel0", "with none said, its first");
		W[0].Place = "doorL";
		SIMTEST_CHECK(C.CanOrder(W, 100000) == ERefusal::NoSuchPlace, "and not for a place it doesn't go");
		// What the blast and paint tools use up is sold for the shed's shelf; what nothing uses up yet is shown, with why.
		const Item* Red = C.Find("use/paint0");
		const Item* Drum = C.Find("use/dieselDrum");
		SIMTEST_CHECK(Red && Red->bSold && Red->bShelf, "paint is sold, for the shelf");
		SIMTEST_CHECK(Drum && !Drum->bSold && !Drum->Why.empty(), "a drum of diesel waits for something that fills from it");
		int Sold = 0, OnShelf = 0;
		for (const Item& I : C.All())
		{
			Sold += (I.Aisle == EAisle::Consumables && I.bSold && !I.bShelf) ? 1 : 0;
			OnShelf += I.bShelf ? 1 : 0;
		}
		SIMTEST_CHECK(Sold >= 19, "diesel, engine oil, gear oil, brake fluid, charged batteries, steel plate, the special machines' twelve spares and the oil seals that aren't endless (Docs/OilLeaks.md) are sold: each comes as a thing to carry");
		const Item* Head = C.Find("use/head_gasket_set");
		SIMTEST_CHECK(Head && Head->bSold && Head->KitId == "headGasketSet", "a head gasket set comes as the kit's own boxed set");
		SIMTEST_CHECK(OnShelf == 20, "sixteen colours and four top coats go on the shelf (primer is endless)");
		const Item* Spanner = C.Find("kit/spanner");
		const Item* Plank = C.Find("kit/plank");
		SIMTEST_CHECK(Spanner && !Spanner->bSold && Plank && Plank->bSold, "a tool every player carries isn't sold; a plank is");
		for (const Item& I : C.All())
			if (I.Aisle == EAisle::Consumables && I.bSold && I.KitId.empty() && !I.bShelf) SIMTEST_CHECK(false, "a sold consumable comes as a thing of the kit, or goes on the shelf");
	}

	SIMTEST_SECTION("The shelf of supplies (S3)");
	{
		using namespace DeadIronWorkshop;
		DeadIronSim::Json ShopJson;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Shop/shop.json", ShopJson), "shop.json reads");
		SupplyTuning T;
		T.Read(ShopJson);
		SIMTEST_CHECK(T.PrimerL == 0.25 && T.PaintL == 0.3 && T.CoatL == 0.15, "the rates are shop.json's");
		SIMTEST_CHECK(T.Start.empty(), "a new game starts with nothing on the shelf: no free supplies (the person, 2026-11-29)");
		// Every job the tools can ask for has something sold that fills it, and nothing sold for the shelf is for no job.
		std::set<std::string> Keys;
		Job J;
		J.Act = EAct::Blast;
		SIMTEST_CHECK(SupplyFor(J).empty(), "a blast takes nothing off the shelf: grit is endless");
		J.Act = EAct::Prime;
		SIMTEST_CHECK(SupplyFor(J).empty(), "priming takes nothing off the shelf: primer is endless (the person, 2026-12-16)");
		for (int N = 0; N < Palette::Count; ++N) { J.Act = EAct::Paint; J.Colour = N; J.Finish = Palette::Finish(N % Palette::FinishCount); Keys.insert(SupplyFor(J)); }
		for (int N = 0; N < Palette::CoatCount; ++N) { J.Act = EAct::Coat; J.Finish = Palette::Coat(N); Keys.insert(SupplyFor(J)); }
		SIMTEST_CHECK(Keys.size() == 20, "20 things the tools use: the colours and the top coats");
		// The stock on the supplies shelves (the person, 2026-11-30): three props, one a class of supplies
		// (Data/Shed/layout.json tags DIShopStock_primer, _paint, _coat). Every supply is in just one.
		{
			Shelf Stock;
			for (const std::string& K : Keys)
			{
				int In = 0;
				for (const char* Class : {"primer", "paint", "coat"}) In += K.compare(0, std::string(Class).size(), Class) == 0 ? 1 : 0;
				if (In != 1) { std::printf("    %s is in %d classes of stock\n", K.c_str(), In); SIMTEST_CHECK(false, "every supply shows as one class of stock on the supplies shelves"); }
			}
			SIMTEST_CHECK(Stock.HaveOf("paint") == 0 && Stock.HaveOf("primer") == 0, "an empty shelf shows no stock");
			Stock.Add("paint3", 2.5);
			Stock.Add("paint11", 1.0);
			Stock.Add("primer", 0.5);
			SIMTEST_CHECK(Stock.HaveOf("paint") == 3.5 && Stock.HaveOf("primer") == 0.5 && Stock.HaveOf("coat") == 0, "the paint prop stands for all the colours together");
			std::string Layout, Row;
			std::ifstream File("Data/Shed/layout.json");
			while (std::getline(File, Row)) Layout += Row + "\n";
			SIMTEST_CHECK(Layout.find("DIShopStock_grit") == std::string::npos && Layout.find("stock grit") == std::string::npos, "no grit on the supplies shelves: it is endless");
			for (const char* Tag : {"DIShopStock_primer", "DIShopStock_paint", "DIShopStock_coat", "DIShopShelfFirst"})
				if (Layout.find(Tag) == std::string::npos) { std::printf("    no %s in Data/Shed/layout.json\n", Tag); SIMTEST_CHECK(false, "the shed has the delivery shelves and the three stock props"); }
			// The shelves upgrade arrives empty (the person, 2026-11-30): nothing in the layout stands on a
			// rack but the stock on the supplies shelves.
			int Dressed = 0;
			for (size_t At = Layout.find("shelves"); At != std::string::npos; At = Layout.find("shelves", At + 1))
				if (Layout.compare(At, 8, "shelves@") == 0 && (At < 9 || Layout.compare(At - 9, 9, "supplies ") != 0)) ++Dressed;
			SIMTEST_CHECK(Dressed == 0, "nothing stands on the shelves upgrade's racks: they come empty");
			SIMTEST_CHECK(Layout.find("\"on\": \"supplies shelves@") != std::string::npos, "the stock stands on the supplies shelves");
		}
		int Missing = 0, Stray = 0;
		for (const std::string& K : Keys)
		{
			const Item* I = C.Find("use/" + K);
			if (!I || !I->bSold || !I->bShelf || I->Amount <= 0 || std::string(SupplyUnit(K)) != I->Unit)
			{
				++Missing;
				std::printf("    nothing sold fills %s\n", K.c_str());
			}
		}
		for (const Item& I : C.All())
			if (I.bShelf && !Keys.count(I.Shelf)) ++Stray;
		for (const auto& KV : T.Start)
			if (!Keys.count(KV.first)) ++Stray;
		SIMTEST_CHECK(Missing == 0, "every job has a pack sold that fills it, in the job's own unit");
		SIMTEST_CHECK(Stray == 0, "and nothing for the shelf is for no job");
		// A tin of a colour's name is the palette's.
		for (int N = 0; N < Palette::Count; ++N)
		{
			const Item* I = C.Find("use/paint" + std::to_string(N));
			std::string Want = std::string("Paint, ") + Palette::Name(N);
			for (size_t K = 7; K < Want.size(); ++K) Want[K] = static_cast<char>(std::tolower(static_cast<unsigned char>(Want[K])));
			if (!I || I->Name != Want || I->Colour != N) { SIMTEST_CHECK(false, "a tin's colour is the palette's"); std::printf("    paint%d is %s, the palette says %s\n", N, I ? I->Name.c_str() : "missing", Want.c_str()); }
		}

		// A door a metre square: both faces. A thin thing is its largest side; a speck still counts.
		SIMTEST_NEAR(SupplyArea(1.0, 1.0, 0.05, T), 2.0, 1e-9, "a door a metre square is two square metres");
		SIMTEST_NEAR(SupplyArea(0.05, 1.2, 0.8, T), 1.92, 1e-9, "whichever way round its box is");
		SIMTEST_NEAR(SupplyArea(0.01, 0.01, 0.01, T), 0.05, 1e-9, "a speck still takes a little");
		Job Blast; Blast.Act = EAct::Blast;
		Job Prime; Prime.Act = EAct::Prime;
		Job Paint; Paint.Act = EAct::Paint; Paint.Colour = 0; Paint.Finish = "gloss";
		Job Coat; Coat.Act = EAct::Coat; Coat.Finish = "clear";
		SIMTEST_NEAR(SupplyNeed(Blast, 2.0, T), 0.0, 1e-9, "blasting it takes nothing: grit is endless");
		SIMTEST_NEAR(SupplyNeed(Prime, 2.0, T), 0.0, 1e-9, "priming it takes nothing: primer is endless");
		SIMTEST_NEAR(SupplyNeed(Paint, 2.0, T), 0.6, 1e-9, "a colour 0.6 of a litre");
		SIMTEST_NEAR(SupplyNeed(Coat, 2.0, T), 0.3, 1e-9, "lacquer 0.3");
		Job Matte = Paint; Matte.Finish = "matte";
		SIMTEST_CHECK(SupplyFor(Matte) == SupplyFor(Paint), "a tin of a colour does any finish of it");

		Shelf S;
		SIMTEST_CHECK(S.Check(Blast, 2.0, T).empty() && S.Check(Prime, 2.0, T).empty(), "a new game's empty shelf: the blaster and the primer gun always work");
		const std::string NoRed = S.Check(Paint, 2.0, T);
		SIMTEST_CHECK(NoRed == "No red paint on the shelf: order a tin in the parts book.", "with no red on the shelf the gun says so, and what to do");
		SIMTEST_NEAR(S.Take(Blast, 2.0, T), 0.0, 1e-9, "the blast takes nothing off the shelf");
		SIMTEST_NEAR(S.Take(Prime, 1.6, T), 0.0, 1e-9, "nor does priming");
		S.Set("paint0", 1.0);
		SIMTEST_NEAR(S.Take(Paint, 1.0, T), 0.3, 1e-9, "a colour takes its paint");
		SIMTEST_NEAR(S.Have("paint0"), 0.7, 1e-9, "0.7 litres left");
		const std::string Short = S.Check(Paint, 4.0, T);
		SIMTEST_CHECK(Short == "Not enough red paint on the shelf for that: it needs 1.2 litres and there's 0.7 litres. Order a tin in the parts book.", "too little for a big part: how much it needs and how much there is");
		SIMTEST_CHECK(S.Check(Paint, 0.4, T).empty(), "but enough for a small part");
		SIMTEST_NEAR(S.Take(Paint, 4.0, T), 0.7, 1e-9, "the last of a tin still goes on");
		SIMTEST_NEAR(S.Have("paint0"), 0.0, 1e-9, "and the shelf never goes below nothing");
		// A tin from the book: the pack's amount.
		const Item* Tin = C.Find("use/paint0");
		S.Add(Tin->Shelf, Tin->Amount);
		SIMTEST_CHECK(S.Check(Paint, 2.0, T).empty(), "a tin of red on the shelf: the gun sprays");
		int Doors = 0;
		while (S.Check(Paint, 2.0, T).empty() && Doors < 100) { S.Take(Paint, 2.0, T); ++Doors; }
		SIMTEST_CHECK(Doors == 4, "a 2.5 litre tin does four doors, both faces");
		SIMTEST_CHECK(SupplyAmount("primer", 1.0) == "1.0 litre" && SupplyAmount("paint3", 0.25) == "0.2 litres" && SupplyName("coat_enamel_black") == "black engine enamel",
			"amounts and names in plain words");
	}

	SIMTEST_SECTION("Second-hand parts, stock and selling (S4)");
	{
		using namespace DeadIronWorkshop;
		DeadIronSim::Json PricesJson, Fleet;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Shop/prices.json", PricesJson), "prices.json reads");
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Contracts/prices.json", Fleet), "the fleet's prices read");
		TradeTuning T;
		T.Read(PricesJson);
		SIMTEST_CHECK(T.DaySeconds == 1800 && T.Sell == 0.15 && T.VehicleUsed == 0.25 && T.RadioWait == 600, "the trade's rules are prices.json's");
		SIMTEST_CHECK(DayOf(0, T) == 0 && DayOf(1799, T) == 0 && DayOf(1800, T) == 1 && DayOf(-5, T) == 0, "a shop day is Dead Iron's half hour of play");
		const Item* Door = C.Find("ranger/doorL");
		const Item* Starter = C.Find("ranger/starter");
		const Item* Plank = C.Find("kit/plank");
		const Item* Track = C.Find("use/filler");
		SIMTEST_CHECK(Door && Starter && Plank && Track, "a door, a starter, a plank and a tin of filler");
		SIMTEST_CHECK(C.Price(*Door, EGrade::Recon) < C.Price(*Door) && C.Price(*Door, EGrade::Used) < C.Price(*Door, EGrade::Recon), "used is cheaper than reconditioned, and that than new");
		SIMTEST_CHECK(Stock(*Plank, EGrade::New, 3, T) == Plenty && Stock(*Plank, EGrade::Used, 3, T) == 0, "kit comes new only");
		SIMTEST_CHECK(Stock(*Track, EGrade::New, 3, T) == 0, "what isn't sold is never in stock");
		// Over a hundred days and every part: the same day reads the same; new is out now and then but never two
		// days running; second-hand comes and goes, never more than the most.
		int Days = 0, NewOut = 0, Twice = 0, ReconIn = 0, UsedIn = 0, Over = 0, Differ = 0, PartsSold = 0;
		for (const Item& I : C.All())
		{
			if (I.Aisle != EAisle::Parts || !I.bSold) continue;
			++PartsSold;
			for (int D = 0; D < 100; ++D)
			{
				++Days;
				const int N = Stock(I, EGrade::New, D, T), R = Stock(I, EGrade::Recon, D, T), U = Stock(I, EGrade::Used, D, T);
				NewOut += N == 0 ? 1 : 0;
				Twice += (N == 0 && Stock(I, EGrade::New, D + 1, T) == 0) ? 1 : 0;
				ReconIn += R > 0 ? 1 : 0;
				UsedIn += U > 0 ? 1 : 0;
				Over += (R > T.Most || U > T.Most || R < 0 || U < 0) ? 1 : 0;
				Differ += (Stock(I, EGrade::Used, D, T) != U || !(Condition(I, EGrade::Used, D) == Condition(I, EGrade::Used, D))) ? 1 : 0;
			}
		}
		std::printf("    %d parts over 100 days: new out %.1f %%, reconditioned in %.1f %%, used in %.1f %%\n", PartsSold, 100.0 * NewOut / Days, 100.0 * ReconIn / Days, 100.0 * UsedIn / Days);
		// (The hands-off run on the PC orders these on a game's first days: Tools/shop_test.ps1.)
		int FirstDays = 0;
		for (const char* Sku : {"ranger/doorL", "ranger/wheel", "ranger/engine"})
			for (int D = 0; D < 2; ++D) FirstDays += Stock(*C.Find(Sku), EGrade::New, D, T) == Plenty ? 0 : 1;
		SIMTEST_CHECK(FirstDays == 0, "a Ranger's door, wheel and engine are in new on a game's first two days");
		int UsedDay = -1;
		for (int D = 0; D < 2 && UsedDay < 0; ++D)
			if (Stock(*C.Find("ranger/bumper"), EGrade::Used, D, T) > 0 && Stock(*C.Find("ranger/bumper"), EGrade::Used, D + 1, T) > 0) UsedDay = D;
		std::printf("    a used Ranger bumper: %d on day 0, %d on day 1: %s\n", Stock(*C.Find("ranger/bumper"), EGrade::Used, 0, T), Stock(*C.Find("ranger/bumper"), EGrade::Used, 1, T), Note(Condition(*C.Find("ranger/bumper"), EGrade::Used, 0)).c_str());
		SIMTEST_CHECK(UsedDay == 0 && !Wrong(Condition(*C.Find("ranger/bumper"), EGrade::Used, 0)).empty(), "and Mr Hughes has a used Ranger bumper, with something wrong, on both");
		SIMTEST_CHECK(Differ == 0, "the same day gives every player the same stock and the same used part");
		SIMTEST_CHECK(NewOut > 0 && NewOut < Days * 0.1, "the makers are short now and then");
		SIMTEST_CHECK(Twice == 0, "never two days running");
		SIMTEST_NEAR(double(ReconIn) / Days, T.ReconIn, 0.03, "a reconditioned one is in about half the days");
		SIMTEST_NEAR(double(UsedIn) / Days, T.UsedIn, 0.03, "a used one about two days in three");
		SIMTEST_CHECK(Over == 0, "never more than the most");

		// What they arrive like. New: the makers' finish. Reconditioned: sound. Used: rusty, and every thing
		// wrong with one has something in the shed that puts it right.
		SIMTEST_CHECK(Condition(*Door, EGrade::New, 5) == PartFinish() && Note(PartFinish()) == "as new", "new is as the makers send it");
		int Unsound = 0, NotRusty = 0, NoCure = 0, Holed = 0, Bent = 0, StarterBent = 0, UsedSeen = 0;
		for (const Item& I : C.All())
		{
			if (I.Aisle != EAisle::Parts || !I.bSold) continue;
			for (int D = 0; D < 30; ++D)
			{
				const PartFinish R = Condition(I, EGrade::Recon, D), U = Condition(I, EGrade::Used, D);
				Unsound += (!Wrong(R).empty() || !Check(R, Job()).empty() || R.Rust <= 0) ? 1 : 0;
				++UsedSeen;
				const std::vector<std::string> W = Wrong(U);
				NotRusty += (W.empty() || W[0] != "rusty") ? 1 : 0;
				for (const std::string& One : W) NoCure += Mends(One).empty() ? 1 : 0;
				Holed += U.Holes > 0 ? 1 : 0;
				Bent += U.Bend > 0 ? 1 : 0;
				StarterBent += (I.Paints.empty() && (U.Holes > 0 || U.Bend > 0)) ? 1 : 0;
			}
		}
		SIMTEST_CHECK(Unsound == 0, "a reconditioned part is sound: a little aged, and paint goes straight on");
		SIMTEST_CHECK(NotRusty == 0, "a used part is rusty: it wants blasting before paint");
		SIMTEST_CHECK(NoCure == 0, "everything wrong with a used part can be put right in the shed");
		SIMTEST_CHECK(Holed > UsedSeen / 10 && Holed < UsedSeen / 2 && Bent > UsedSeen / 20 && Bent < UsedSeen / 3, "some used panels are rusted through, some bent");
		SIMTEST_CHECK(StarterBent == 0, "only a panel is holed or bent");
		PartFinish Bad;
		Bad.Rust = 0.5; Bad.Holes = 0.2; Bad.Bend = 0.3;
		SIMTEST_CHECK(Note(Bad) == "rusty, rusted through in places, bent", "the note says what is wrong");
		PartFinish Aged; Aged.Rust = 0.08;
		SIMTEST_CHECK(Note(Aged) == "sound, a little aged", "or that it is sound");

		// Selling: a good one for a small share of new, less for what is wrong, never under scrap.
		const Item* Engine = C.Find("ranger/engine");
		SIMTEST_CHECK(Engine != nullptr, "the Ranger's engine");
		const int Good = SellPrice(C, *Engine, PartFinish(), T);
		SIMTEST_CHECK(Good >= 10 && Good < C.Price(*Engine, EGrade::Used), "a good engine sells for something, and less than a used one costs");
		SIMTEST_CHECK(SellPrice(C, *Engine, Bad, T) < Good && SellPrice(C, *Engine, Bad, T) >= 1, "a rusty, holed, bent one for less");
		SIMTEST_CHECK(SellPrice(C, *Door, PartFinish(), T) < C.Price(*Door, EGrade::Used), "a door for less than a used door costs");
		PartFinish Wreck; Wreck.Rust = 1; Wreck.Holes = 1; Wreck.Bend = 1;
		SIMTEST_CHECK(Engine && SellPrice(C, *Engine, Wreck, T) >= static_cast<int>(Engine->Kg * T.ScrapPerKg) && SellPrice(C, *Engine, Wreck, T) >= 1 && SellPrice(C, *Engine, Wreck, T) * 5 <= Good, "one past saving goes for little more than its weight in scrap");
		SIMTEST_CHECK(SellPrice(C, *Plank, PartFinish(), T) == 0, "only parts are bought back");
		int Pumps = 0;
		for (const Item& I : C.All())
		{
			if (I.Aisle != EAisle::Parts || !I.bSold) continue;
			for (int D = 0; D < 10; ++D)
				for (EGrade G : {EGrade::New, EGrade::Recon, EGrade::Used})
					if (SellPrice(C, I, Condition(I, G, D), T) >= C.Price(I, G)) { ++Pumps; if (Pumps < 5) std::printf("    %s sells for %d and costs %d\n", I.Sku.c_str(), SellPrice(C, I, Condition(I, G, D), T), C.Price(I, G)); }
		}
		SIMTEST_CHECK(Pumps == 0, "nothing sells for as much as it costs");
		// Stripping a vehicle the board sells never pays: all her parts, good as new, come to less than she costs.
		const DeadIronSim::Json* Kinds = Fleet.Get("kinds");
		int Pays = 0, Priced = 0, WreckPays = 0;
		for (const auto& K : C.Kinds())
		{
			int Sum = 0;
			for (const Item& I : C.All())
				if (I.Aisle == EAisle::Parts && I.Kind == K.first) Sum += SellPrice(C, I, PartFinish(), T) * static_cast<int>(std::max<size_t>(1, I.Places.size()));
			const int Costs = static_cast<int>(Kinds ? Kinds->Num(K.first, Fleet.Num("other", 400)) : 0);
			std::printf("    %-10s costs %5d, her parts sell for %4d\n", K.first.c_str(), Costs, Sum);
			++Priced;
			// (Bought in a worse condition her parts are worn too: SimTest/Sale deals her in each condition and
			// checks her parts, as they come, fetch less than she costs. Here: good as new, under her list price.)
			const int Used = SecondHandVehicle(Costs, T);
			Pays += (Sum >= Costs * 0.8 || Used >= Costs || Used < 1) ? 1 : 0;
			// (A wreck is cheapest of all, and her parts are rusted through: sold as she comes they must not fetch her price.)
			if (const VehicleCondition* WreckIn = ConditionOf(T, "wreck"))
			{
				PartFinish Rotten;
				Rotten.Rust = 1.0;
				Rotten.Holes = 0.5;
				int Scrap = 0;
				for (const Item& I : C.All())
					if (I.Aisle == EAisle::Parts && I.Kind == K.first) Scrap += SellPrice(C, I, Rotten, T) * static_cast<int>(std::max<size_t>(1, I.Places.size()));
				WreckPays += Scrap >= VehiclePriceIn(Costs, *WreckIn) ? 1 : 0;
			}
		}
		SIMTEST_CHECK(Priced >= 9 && Pays == 0, "every vehicle's parts, sold as good as new, fetch well under what she costs");
		SIMTEST_CHECK(WreckPays == 0, "a wreck's rotten parts fetch less than she costs");
		// The four conditions a truck is ordered in (the person, 2026-11-30).
		SIMTEST_CHECK(T.Conditions.size() == 4 && T.Conditions[0].Id == "new" && T.Conditions[1].Id == "rough" && T.Conditions[2].Id == "dead" && T.Conditions[3].Id == "wreck",
			"four conditions: new, rough runner, won't run, wreck");
		{
			bool bDown = true, bKnown = true;
			for (size_t K = 0; K < T.Conditions.size(); ++K)
			{
				const VehicleCondition& V = T.Conditions[K];
				if (K > 0 && (V.Share >= T.Conditions[K - 1].Share || V.Age <= T.Conditions[K - 1].Age)) bDown = false;
				if (V.Name.empty() || V.About.empty() || V.Fix.empty()) bKnown = false;
				SIMTEST_CHECK(VehiclePriceIn(0, V) == 0, "the free first truck is free in any condition");
			}
			SIMTEST_CHECK(bDown, "each condition is cheaper and older than the one before");
			SIMTEST_CHECK(bKnown, "each has a name, a line about it and a state to be found in");
			const VehicleCondition* New = ConditionOf(T, "new");
			const VehicleCondition* Rough = ConditionOf(T, "rough");
			SIMTEST_CHECK(ConditionOf(T, "New") == New && ConditionOf(T, "WRECK") == ConditionOf(T, "wreck") && New, "a condition is found whatever the case of its id (an Unreal name changes it)");
			SIMTEST_CHECK(New && New->Share == 1.0 && New->Age == 0.0 && New->Fix == "healthy" && VehiclePriceIn(250, *New) == 250, "a new one is sound, at the list price");
			SIMTEST_CHECK(Rough && Rough->Fix == "neglected" && VehiclePriceIn(250, *Rough) == 125, "a runner has stood but has no fault (fix_test); at 250 it is 125");
			SIMTEST_CHECK(ConditionOf(T, "dead") && T.VehicleUsed == ConditionOf(T, "dead")->Share && !ConditionOf(T, "mint"), "the old second-hand truck is the one that won't run");
		}
		SIMTEST_CHECK(SecondHandVehicle(0, T) == 0 && SecondHandVehicle(250, T) == 63, "no second-hand one of a free truck; at 250 it is 63 second-hand");
	}

	SIMTEST_SECTION("Prices sit with what contracts pay");
	{
		DeadIronSim::Json T;
		std::string Err;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Contracts/types.json", T, &Err), "Data/Contracts/types.json reads");
		double Least = 1e9, Most = 0;
		if (const DeadIronSim::Json* Types = T.Get("types"))
			for (const DeadIronSim::Json& E : Types->A)
			{
				Least = std::min(Least, E.Num("pay"));
				Most = std::max(Most, E.Num("pay"));
			}
		const Item* Diesel = C.Find("use/diesel");
		const Item* Starter = C.Find("ranger/starter");
		const Item* Engine = C.Find("ranger/engine");
		SIMTEST_CHECK(Diesel && Diesel->Price * 4 <= Least, "the cheapest job buys its can of diesel four times over");
		SIMTEST_CHECK(Starter && Starter->Price <= Least * 2, "and a heavy starter motor is about two of the cheapest jobs (1980 prices)");
		SIMTEST_CHECK(Engine && Engine->Price > Least * 4 && Engine->Price <= Most, "an engine is a big job's pay, not beyond the biggest");
		int Whole = 0;
		Filter F;
		F.Kind = "ranger";
		F.bSoldOnly = true;
		for (const Item* I : C.List(F)) Whole += I->Price * static_cast<int>(I->Places.size());
		std::printf("    every Ranger part new: %d pounds\n", Whole);
		SIMTEST_CHECK(Whole > 500, "a whole Ranger in new parts costs more than buying her as found");
	}

	SIMTEST_SECTION("The parts book takes the click, not the noticeboard beside it");
	{
		// The person, 0.7.1: "the click spot for the shop catalogue is very fussy and often selects the
		// noticeboard". In every shed as laid out (Data/Shed/placed.json, sizes from measured.json): a look
		// at any part of the book from anywhere within reach is on the book; a look at the noticeboard is
		// not; and Sim/Shop/Aim.h's rule is the one the game's hands use.
		DeadIronSim::Json Placed, Measured;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Shed/placed.json", Placed) && DeadIronSim::Json::ParseFile("Data/Shed/measured.json", Measured), "the shed's layout and sizes read");
		const DeadIronSim::Json* Sizes = Measured.Get("props") ? Measured.Get("props") : &Measured;
		// A wall-hung prop's box in the level: its back on the wall at loc, its width along the wall, its
		// model's y up and its model's z out from the wall.
		const auto BoxOf = [&](const DeadIronSim::Json& Actor, AimBox& Out, AimV& OutDir) {
			const DeadIronSim::Json* Size = Sizes->Get(Actor.Str("prop"));
			const DeadIronSim::Json* Loc = Actor.Get("loc");
			if (!Size || !Loc || !Size->Get("min") || !Size->Get("max")) return false;
			const DeadIronSim::Json& Lo = *Size->Get("min");
			const DeadIronSim::Json& Hi = *Size->Get("max");
			const double Yaw = (Actor.Num("yaw") + 90.0) * 3.14159265358979 / 180.0;
			OutDir = {std::cos(Yaw), std::sin(Yaw), 0.0};
			const double X = Loc->At(0), Y = Loc->At(1), Z = Loc->At(2);
			const double W = std::max(std::fabs(Lo.At(0)), std::fabs(Hi.At(0))) * 100.0, Deep = Hi.At(2) * 100.0;
			const double Xs[2] = {X + OutDir.y * W, X - OutDir.y * W}, Ys[2] = {Y - OutDir.x * W, Y + OutDir.x * W};
			Out.Lo = {std::min({Xs[0], Xs[1], Xs[0] + OutDir.x * Deep, Xs[1] + OutDir.x * Deep}), std::min({Ys[0], Ys[1], Ys[0] + OutDir.y * Deep, Ys[1] + OutDir.y * Deep}), Z + Lo.At(1) * 100.0};
			Out.Hi = {std::max({Xs[0], Xs[1], Xs[0] + OutDir.x * Deep, Xs[1] + OutDir.x * Deep}), std::max({Ys[0], Ys[1], Ys[0] + OutDir.y * Deep, Ys[1] + OutDir.y * Deep}), Z + Hi.At(1) * 100.0};
			return true;
		};
		const auto Towards = [](const AimV& From, const AimV& To, double& Far) {
			const AimV D{To.x - From.x, To.y - From.y, To.z - From.z};
			Far = std::sqrt(D.x * D.x + D.y * D.y + D.z * D.z);
			return AimV{D.x / Far, D.y / Far, D.z / Far};
		};
		const double Reach = 260.0;   // UDIShopHands::Reach
		int Sheds = 0;
		if (const DeadIronSim::Json* All = Placed.Get("sheds"))
			for (const auto& Shed : All->O)
			{
				const DeadIronSim::Json* Actors = Shed.second.Get("actors");
				if (!Actors) continue;
				AimBox Book, Board;
				AimV Out, BoardOut;
				bool bBook = false, bBoard = false;
				for (const DeadIronSim::Json& A : Actors->A)
				{
					if (A.Str("label") == "parts book") bBook = BoxOf(A, Book, Out);
					if (A.Str("label") == "noticeboard") bBoard = BoxOf(A, Board, BoardOut);
				}
				if (!bBook && !bBoard) continue;
				if (!bBook || !bBoard) { std::printf("    %s: the parts book or the noticeboard has no box\n", Shed.first.c_str()); SIMTEST_CHECK(false, "both hang in the shed, with sizes"); continue; }
				++Sheds;
				const AimV Mid = Book.Mid();
				const AimV Along{-Out.y, Out.x, 0.0};   // along the wall
				const double SideOfBoard = (Board.Mid().x - Mid.x) * Along.x + (Board.Mid().y - Mid.y) * Along.y > 0 ? 1.0 : -1.0;
				const double HalfW = std::fabs(Along.x) > 0.5 ? (Book.Hi.x - Book.Lo.x) / 2 : (Book.Hi.y - Book.Lo.y) / 2;
				const double Deep = std::fabs(Out.x) > 0.5 ? Book.Hi.x - Book.Lo.x : Book.Hi.y - Book.Lo.y;
				int Looks = 0, Missed = 0, BoardLooks = 0, Stolen = 0;
				for (double Back = 60.0; Back <= 220.0; Back += 20.0)
					for (double Side = -140.0; Side <= 140.0; Side += 20.0)
						for (double EyeZ : {120.0, 165.0, 180.0})
						{
							const AimV Eye{Mid.x + Out.x * (Back + Deep / 2) + Along.x * Side, Mid.y + Out.y * (Back + Deep / 2) + Along.y * Side, EyeZ};
							// Every part of the book: across it, up it, from the wall to its front edge.
							for (double U = -1.0; U <= 1.0; U += 0.5)
								for (double V = 0.0; V <= 1.0; V += 0.25)
									for (double Q = -0.5; Q <= 0.5; Q += 0.5)
									{
										const AimV To{Mid.x + Along.x * U * HalfW + Out.x * Q * Deep, Mid.y + Along.y * U * HalfW + Out.y * Q * Deep, Book.Lo.z + V * (Book.Hi.z - Book.Lo.z)};
										double Far = 0.0, Dist = 0.0;
										bool bSquare = false;
										const AimV Dir = Towards(Eye, To, Far);
										if (Far > Reach - 20.0) continue;
										++Looks;
										if (!OnBook(Eye, Dir, Reach, Book, &Board, 1, Dist, bSquare) || !bSquare || Dist > Far + 0.01) ++Missed;
									}
							// The noticeboard, from in front of it or the far side of it: never the book.
							if (Side * SideOfBoard < 30.0) continue;
							for (double U = -0.8; U <= 0.8; U += 0.4)
								for (double V = 0.15; V <= 0.9; V += 0.25)
								{
									const AimV BM = Board.Mid();
									const double BW = std::fabs(Along.x) > 0.5 ? (Board.Hi.x - Board.Lo.x) / 2 : (Board.Hi.y - Board.Lo.y) / 2;
									// (Its near edge is left to the book: the click box reaches a hand's width over it.)
									if (U * BW * -SideOfBoard > BW - 25.0) continue;
									const AimV To{BM.x + Along.x * U * BW, BM.y + Along.y * U * BW, Board.Lo.z + V * (Board.Hi.z - Board.Lo.z)};
									double Far = 0.0, Dist = 0.0;
									bool bSquare = false;
									const AimV Dir = Towards(Eye, To, Far);
									if (Far > Reach) continue;
									++BoardLooks;
									if (OnBook(Eye, Dir, Reach, Book, &Board, 1, Dist, bSquare)) ++Stolen;
								}
						}
				std::printf("    %s: %d looks at the parts book, %d not on it; %d looks at the noticeboard, %d taken by the book\n", Shed.first.c_str(), Looks, Missed, BoardLooks, Stolen);
				SIMTEST_CHECK(Looks > 2000 && Missed == 0, "a look at any part of the parts book, from anywhere within reach, is on the book");
				SIMTEST_CHECK(BoardLooks > 300 && Stolen == 0, "a look at the noticeboard from in front of it is not on the book");
				// As it went wrong: stood in front of the board's near edge, nearer the board's middle than the
				// book's, the crosshair on the open book.
				{
					const AimV Eye{Mid.x + Out.x * 90.0 + Along.x * SideOfBoard * 60.0, Mid.y + Out.y * 90.0 + Along.y * SideOfBoard * 60.0, 165.0};
					double Far = 0.0, Dist = 0.0, ToBoard = 0.0;
					bool bSquare = false;
					const AimV Dir = Towards(Eye, {Mid.x, Mid.y, Book.Lo.z + 18.0}, Far);
					Towards(Eye, Board.Mid(), ToBoard);
					SIMTEST_CHECK(OnBook(Eye, Dir, Reach, Book, &Board, 1, Dist, bSquare) && bSquare, "the crosshair on the open book is the book's click, stood towards the board");
				}
				// Out of reach, or looking away: not the book.
				{
					double Far = 0.0, Dist = 0.0;
					bool bSquare = false;
					const AimV Eye{Mid.x + Out.x * 400.0, Mid.y + Out.y * 400.0, 165.0};
					SIMTEST_CHECK(!OnBook(Eye, Towards(Eye, Mid, Far), Reach, Book, &Board, 1, Dist, bSquare), "from four metres the book is out of reach");
					const AimV Near{Mid.x + Out.x * 100.0, Mid.y + Out.y * 100.0, 165.0};
					SIMTEST_CHECK(!OnBook(Near, AimV{Out.x, Out.y, 0.0}, Reach, Book, &Board, 1, Dist, bSquare), "with your back to it, it is not looked at");
				}
			}
		SIMTEST_CHECK(Sheds >= 2, "the yard's and the estate's sheds both have the book by the board");
	}

	SIMTEST_SECTION("The book shows only what you have discovered (Docs/Discovery.md)");
	{
		Catalogue D = C;
		std::vector<std::string> Hide;
		for (const auto& K : C.Kinds())
			if (K.first != "scout") Hide.push_back(K.first);
		D.Hide(Hide);
		const std::vector<std::pair<std::string, std::string>> Shown = D.ShownKinds();
		SIMTEST_CHECK(Shown.size() == 1 && Shown.front().first == "scout" && D.Kinds().size() == C.Kinds().size(), "a new game's book shows the Scout alone, and still knows every kind");
		const std::vector<Chapter> Book = D.Contents(30);
		bool bScoutOnly = true;
		for (const Chapter& Ch : Book) bScoutOnly = bScoutOnly && (Ch.Kind.empty() || Ch.Kind == "scout");
		SIMTEST_CHECK(bScoutOnly && Book.size() == 3 && Book.front().Kind == "scout" && Book.front().Page == 2, "its contents: the Scout's chapter on page 2, then the kit and the consumables");
		Filter All;
		bool bNoHidden = true;
		for (const Item* I : D.List(All)) bNoHidden = bNoHidden && ((I->Aisle != EAisle::Parts && I->Aisle != EAisle::Upgrades) || I->Kind == "scout");
		Filter Ups;
		Ups.Aisle = EAisle::Upgrades;
		for (const Item* I : D.List(Ups)) bNoHidden = bNoHidden && I->Kind == "scout";
		SIMTEST_CHECK(!Book.empty() && !Book.front().Sections.empty() && Book.front().Sections.back().Kind == "scout", "the Scout's chapter ends with its upgrades");
		Filter Look;
		Look.Search = "ranger";
		bool bLookHidden = false;
		for (const Item* I : D.List(Look)) bLookHidden = bLookHidden || (I->Aisle == EAisle::Parts && I->Kind == "ranger");
		SIMTEST_CHECK(bNoHidden && !bLookHidden, "no part of an undiscovered kind is listed, browsed or looked up");
		SIMTEST_CHECK(D.Find("ranger/doorL") && D.ForPlace("ranger", "doorL"), "its parts are still found by number (a wreck's value, a part already in the yard)");
		Hide.erase(std::remove(Hide.begin(), Hide.end(), std::string("ranger")), Hide.end());
		D.Hide(Hide);
		SIMTEST_CHECK(D.ShownKinds().size() == 2 && D.Contents(30).front().Kind == "ranger", "a Ranger surveyed: its chapter goes in, in the book's own order (the Ranger first)");
		D.Hide({});
		SIMTEST_CHECK(D.Contents(30).size() == C.Contents(30).size(), "nothing hidden: the whole book");
	}

	return SimTest::Finish("shop_test");
}

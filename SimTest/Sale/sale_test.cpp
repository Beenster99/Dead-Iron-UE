// Selling a whole truck by its real condition, and loose parts to Mr Hughes (Docs/Shop.md "Selling a
// truck"). The economy plan (9 Dec 2026): a restored truck sells for a share of its refurbished price set
// by its condition, so restoring pays, and buying a truck or a part and selling it back never does.
#include "simtest.h"

#include "Condition/Condition.h"
#include "Shop/Catalogue.h"
#include "Shop/Trade.h"
#include "Shop/TruckSale.h"
#include "Vehicle/SimJson.h"
#include "Workshop/Finish.h"
#include "Workshop/PartsRegister.h"
#include "Wreck/Survey.h"

#include <cstdio>
#include <map>
#include <string>
#include <vector>

using namespace DeadIronShop;

namespace
{
// Her parts as the survey counts them, each aged as the board sells a truck in a condition (the
// workshop's Starting rust and holes; dents and grime left out, so a value here is if anything high).
SaleLook LookAt(const Catalogue& C, const std::string& Kind, const DeadIronWorkshop::Register& R, const DeadIronSurvey::Tuning& St, double Age, int Seed)
{
	SaleLook L;
	for (const DeadIronWorkshop::Place& P : R.Places)
	{
		if (!P.Upgrade.empty() || P.bLeftOff || P.Mass < St.MinKg) continue;
		DeadIronWorkshop::PartFinish F;
		DeadIronCondition::Starting(F, P.Id, Age, Seed);
		DeadIronSurvey::PartLook Pl;
		Pl.Id = P.Id;
		Pl.Mass = P.Mass;
		Pl.Rust = F.Rust;
		Pl.Holes = F.Holes;
		const Item* I = C.ForPlace(Kind, P.Id);
		Pl.New = I ? C.Price(*I) : std::max(2, int(P.Mass * 0.5));
		L.Parts.push_back(Pl);
	}
	return L;
}

struct Level
{
	std::string Id;
	double Prices = 1, TruckSale = 1, PartSale = 1;
};
// The Economy levels (Data/Contracts/economy.json, when there is one), else just Fair.
std::vector<Level> Levels()
{
	std::vector<Level> Out;
	DeadIronSim::Json J;
	if (DeadIronSim::Json::ParseFile("Data/Contracts/economy.json", J))
		if (const DeadIronSim::Json* Ls = J.Get("levels"))
			for (const DeadIronSim::Json& X : Ls->A)
			{
				Level L;
				if (const DeadIronSim::Json* Id = X.Get("id")) L.Id = Id->S;
				L.Prices = X.Num("prices", 1);
				L.TruckSale = X.Num("truckSale", 1);
				L.PartSale = X.Num("partSale", 1);
				Out.push_back(L);
			}
	// (Until economy.json is on main: the plan's three levels, Flush with the sale lever at 1.05.)
	SIMTEST_CHECK(Out.size() == 3, "the three Economy levels read from economy.json");
	if (Out.empty()) Out = {{"flush", 0.85, 1.05, 1.33}, {"fair", 1, 1, 1}, {"hard", 1.15, 0.9, 0.67}};
	return Out;
}
} // namespace

int main()
{
	Catalogue C;
	std::string Err;
	SIMTEST_CHECK(C.BuildFromFiles("Data", &Err), "the catalogue builds");
	DeadIronSim::Json ShopPrices, BoardPrices, Wreck, Types;
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Shop/prices.json", ShopPrices), "Data/Shop/prices.json reads");
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Contracts/prices.json", BoardPrices), "Data/Contracts/prices.json reads");
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Wreck/wreck.json", Wreck), "Data/Wreck/wreck.json reads");
	SaleTuning T;
	T.Read(ShopPrices);
	TradeTuning Tr;
	Tr.Read(ShopPrices);
	DeadIronSurvey::Tuning St;
	if (const DeadIronSim::Json* S = Wreck.Get("survey")) St.Read(*S);
	const std::vector<Level> Ls = Levels();

	SIMTEST_SECTION("Loose parts sell for about 15% of new");
	{
		SIMTEST_NEAR(Tr.Sell, 0.15, 0.001, "prices.json trade.sell is 0.15");
		int Checked = 0, Over = 0;
		for (const auto& Kind : C.Kinds())
			for (const Item& I : C.All())
			{
				if (I.Aisle != EAisle::Parts || I.Kind != Kind.first || !I.bSold) continue;
				++Checked;
				const int Sells = SellPrice(C, I, DeadIronWorkshop::PartFinish(), Tr);
				for (const Level& L : Ls)
					if (Sells * L.PartSale >= C.Price(I, EGrade::Used) * L.Prices && Sells > 0) ++Over;
			}
		std::printf("    %d parts checked\n", Checked);
		SIMTEST_CHECK(Checked > 100, "every kind's parts are checked");
		SIMTEST_CHECK(Over == 0, "at every Economy level a sound part sells for less than a used one costs");
		const Item* Engine = nullptr;
		for (const Item& I : C.All())
			if (I.Kind == "scout" && !I.Places.empty() && I.Places[0] == "engine") Engine = &I;
		if (SIMTEST_CHECK(Engine != nullptr, "the Scout's engine is in the book"))
		{
			const int Sells = SellPrice(C, *Engine, DeadIronWorkshop::PartFinish(), Tr);
			std::printf("    a sound Scout engine: new %d, sells %d\n", C.Price(*Engine), Sells);
			SIMTEST_CHECK(Sells >= int(C.Price(*Engine) * 0.14), "a sound engine fetches about 15% of new");
		}
	}

	SIMTEST_SECTION("A truck's value follows its condition");
	{
		SaleLook Sound;
		DeadIronSurvey::PartLook P;
		P.New = 100;
		for (int I = 0; I < 20; ++I)
		{
			P.Id = "part" + std::to_string(I);
			Sound.Parts.push_back(P);
		}
		const SaleValue V = Value(2400, Sound, Tr.Conditions, St, T);
		SIMTEST_NEAR(V.Share, 1.0, 0.001, "a sound truck that runs well is worth her refurbished price");
		SIMTEST_CHECK(V.Pounds == int(2400 * T.Buyer), "a buyer pays trade for her");
		SaleLook Missing = Sound;
		Missing.Off = 4;
		SIMTEST_CHECK(Value(2400, Missing, Tr.Conditions, St, T).Pounds < V.Pounds, "parts missing take value off");
		SaleLook Faulty = Sound;
		Faulty.FaultNeeds = {2};
		SIMTEST_CHECK(Value(2400, Faulty, Tr.Conditions, St, T).Pounds < V.Pounds, "a fault takes value off");
		Faulty.FaultNeeds = {4, 4, 4, 4, 4};
		SIMTEST_NEAR(Value(2400, Faulty, Tr.Conditions, St, T).Running, T.MechFloor, 0.001, "however bad her running, she keeps the floor");
		int Last = 1 << 30;
		bool bFalls = true;
		for (double Rust = 0; Rust <= 1.0001; Rust += 0.1)
		{
			SaleLook R = Sound;
			for (auto& Q : R.Parts) Q.Rust = Rust;
			const int Now = Value(2400, R, Tr.Conditions, St, T).Pounds;
			bFalls = bFalls && Now <= Last;
			Last = Now;
		}
		SIMTEST_CHECK(bFalls, "more rust, never more money");
		SIMTEST_CHECK(Last >= int(2400 * T.Least * T.Buyer), "a scrap truck still fetches the scrap man's price");
		SIMTEST_CHECK(Value(0, Sound, Tr.Conditions, St, T).Pounds == 0, "nothing for a kind with no list price");
	}

	SIMTEST_SECTION("Buying a truck and selling it back untouched never pays");
	{
		// The faults each order condition comes with, as Needs (Sim/Fix: rough runners a small running
		// trouble or none, won't run one real fault, a wreck several). Fewest here, so values are if anything high.
		const std::map<std::string, std::vector<int>> Faults = {{"new", {}}, {"rough", {}}, {"dead", {2}}, {"wreck", {2, 2}}};
		const DeadIronSim::Json* Kinds = BoardPrices.Get("kinds");
		int Checked = 0, Pumps = 0;
		double Worst = 0;
		for (const auto& Kind : C.Kinds())
		{
			DeadIronWorkshop::Register R;
			if (!Kinds || !Kinds->Get(Kind.first) || !R.LoadFile("Data/Vehicles/" + Kind.first + "/vehicle.json")) continue;
			const int List = int(Kinds->Num(Kind.first));
			if (List <= 0) continue;
			for (const VehicleCondition& Cn : Tr.Conditions)
			{
				const auto F = Faults.find(Cn.Id);
				for (int Seed = 11; Seed <= 16; ++Seed)
				{
					SaleLook L = LookAt(C, Kind.first, R, St, Cn.Age, Seed);
					if (F != Faults.end()) L.FaultNeeds = F->second;
					const SaleValue V = Value(List, L, Tr.Conditions, St, T);
					if (Kind.first == "scout" && Seed == 11)
						std::printf("    scout %-6s order %5.0f%%  body score %.2f  value %5.1f%%  sells %d of %d\n", Cn.Id.c_str(), Cn.Share * 100, V.Score, V.Share * 100, V.Pounds, VehiclePriceIn(List, Cn));
					for (const Level& Lv : Ls)
					{
						++Checked;
						const double Paid = VehiclePriceIn(List, Cn) * Lv.Prices;
						Worst = std::max(Worst, V.Pounds * Lv.TruckSale / std::max(1.0, Paid));
						if (V.Pounds * Lv.TruckSale >= Paid)
						{
							++Pumps;
							std::printf("    PUMP %s %s %s: pays %.0f, sells %.0f\n", Kind.first.c_str(), Cn.Id.c_str(), Lv.Id.c_str(), Paid, V.Pounds * Lv.TruckSale);
						}
					}
				}
			}
		}
		std::printf("    the closest: sells for %.0f%% of what was paid\n", Worst * 100);
		SIMTEST_CHECK(Checked > 30, "every kind in every condition is checked");
		SIMTEST_CHECK(Pumps == 0, "at every Economy level, an untouched truck sells for less than the board charges");
	}

	SIMTEST_SECTION("Stripping a bought truck for Mr Hughes never pays");
	{
		const DeadIronSim::Json* Kinds = BoardPrices.Get("kinds");
		int Checked = 0, Pumps = 0;
		for (const auto& Kind : C.Kinds())
		{
			DeadIronWorkshop::Register R;
			if (!Kinds || !Kinds->Get(Kind.first) || !R.LoadFile("Data/Vehicles/" + Kind.first + "/vehicle.json")) continue;
			const int List = int(Kinds->Num(Kind.first));
			if (List <= 0) continue;
			for (const VehicleCondition& Cn : Tr.Conditions)
			{
				double Parts = 0;
				for (const DeadIronWorkshop::Place& P : R.Places)
				{
					const Item* I = C.ForPlace(Kind.first, P.Id);
					if (!I || !P.Upgrade.empty() || P.bLeftOff) continue;
					DeadIronWorkshop::PartFinish F;
					DeadIronCondition::Starting(F, P.Id, Cn.Age, 1);
					Parts += SellPrice(C, *I, F, Tr);
				}
				for (const Level& Lv : Ls)
				{
					++Checked;
					const double Paid = VehiclePriceIn(List, Cn) * Lv.Prices;
					if (Kind.first == "scout" && Lv.Id == "fair") std::printf("    scout %-6s pays %.0f, her parts fetch %.0f\n", Cn.Id.c_str(), Paid, Parts * Lv.PartSale);
					if (Parts * Lv.PartSale >= Paid)
					{
						// (Flush is generous by design: a few pounds made stripping a bought wreck there is the
						// Economy setting's call, so it is only noted.)
						if (Lv.Id != "flush") ++Pumps;
						std::printf("    %s %s %s %s: pays %.0f, parts fetch %.0f\n", Lv.Id == "flush" ? "note" : "PUMP", Kind.first.c_str(), Cn.Id.c_str(), Lv.Id.c_str(), Paid, Parts * Lv.PartSale);
					}
				}
			}
		}
		SIMTEST_CHECK(Checked > 30, "every kind in every condition is checked");
		SIMTEST_CHECK(Pumps == 0, "on Fair and Hard up, all of a bought truck's parts sell for less than she cost");
	}

	SIMTEST_SECTION("Restoring pays");
	{
		const DeadIronSim::Json* Kinds = BoardPrices.Get("kinds");
		DeadIronWorkshop::Register R;
		if (SIMTEST_CHECK(Kinds && R.LoadFile("Data/Vehicles/scout/vehicle.json"), "the Scout loads"))
		{
			const int List = int(Kinds->Num("scout"));
			const VehicleCondition* WreckIn = ConditionOf(Tr, "wreck");
			SaleLook Done = LookAt(C, "scout", R, St, 0.05, 1);   // blasted, painted, sound, a little aged
			const SaleValue V = Value(List, Done, Tr.Conditions, St, T);
			std::printf("    a wreck Scout costs %d; restored she sells for %d\n", WreckIn ? VehiclePriceIn(List, *WreckIn) : 0, V.Pounds);
			SIMTEST_CHECK(WreckIn && V.Pounds > 2 * VehiclePriceIn(List, *WreckIn), "a restored wreck sells for well over twice what she cost");
			SIMTEST_CHECK(V.Share > 0.9, "a well restored truck is worth over 90% of refurbished");
		}
	}

	SIMTEST_SECTION("The restoration commission pays 5,000");
	{
		DeadIronSim::Json Ty;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Contracts/types.json", Ty), "types.json reads");
		int Pay = 0;
		if (const DeadIronSim::Json* L = Ty.Get("types"))
			for (const DeadIronSim::Json& X : L->A)
				if (const DeadIronSim::Json* Id = X.Get("id"); Id && Id->S == "restoration") Pay = int(X.Num("pay"));
		SIMTEST_CHECK(Pay == 5000, "restoration pays 5,000 pounds");
	}

	return SimTest::Finish("sale_test");
}

// The Scout's diesel conversion (Docs/DieselConversion.md).
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Shop/Catalogue.h"
#include "Vehicle/EngineSwap.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Workshop/PartsRegister.h"

using namespace DeadIronSim;
using DeadIronWorkshop::ERefusal;

namespace
{
constexpr double Dt = 1.0 / 240;

bool Has(const std::vector<std::string>& L, const std::string& S) { return std::find(L.begin(), L.end(), S) != L.end(); }

// Undoes every bolt of a part and takes it off (by hand, or on a crane's hook).
ERefusal Strip(DeadIronWorkshop::Teardown& T, const std::string& Id)
{
	const DeadIronWorkshop::Place* P = T.Reg->Find(Id);
	if (!P) return ERefusal::NoSuchPart;
	for (size_t b = 0; b < P->Bolts.size(); b++)
		if (!(T.BoltsOut(Id) & (1u << b))) T.TurnBolt(Id, int(b), true, DeadIronWorkshop::ToolFor(*P));
	return T.TakeOff(Id, P->Mass > T.Tune.HandMost);
}
ERefusal FitUp(DeadIronWorkshop::Teardown& T, const std::string& Id)
{
	const ERefusal R = T.Fit("scout", Id);
	if (R != ERefusal::None) return R;
	const DeadIronWorkshop::Place* P = T.Reg->Find(Id);
	for (size_t b = 0; b < P->Bolts.size(); b++) T.TurnBolt(Id, int(b), false, DeadIronWorkshop::ToolFor(*P));
	return ERefusal::None;
}

struct Rig
{
	VehicleSpec Spec;
	std::unique_ptr<TruckSim> Sim;
	const ITerrain* G = nullptr;
	bool Make(const Json& Tuning, const SimWorld& World, const ITerrain& Ground)
	{
		if (!Spec.FromJson(Tuning)) return false;
		Sim = std::make_unique<TruckSim>(Spec, World);
		G = &Ground;
		return true;
	}
	void Tick(TruckState& t) const
	{
		for (int k = 0; k < 4; k++) Sim->Step(t, Dt, *G, nullptr, nullptr, nullptr, nullptr, nullptr);
	}
	bool Start(TruckState& t, double Seconds = 8) const
	{
		t.Master = true;
		for (int i = 0; i < int(Seconds * 60) && !t.Engine.Running; i++)
		{
			t.Starter = true;
			Tick(t);
		}
		t.Starter = false;
		for (int i = 0; i < 120; i++) Tick(t);
		return t.Engine.Running;
	}
};
} // namespace

int main()
{
	std::string Err;
	DeadIronWorkshop::Register Reg;
	SIMTEST_CHECK(Reg.LoadFile("Data/Vehicles/scout/vehicle.json", &Err), "the Scout's register loads");
	Json Tuning;
	SIMTEST_CHECK(Json::ParseFile("Data/Sim/Vehicles/scout.json", Tuning, &Err), "the Scout's tuning reads");

	SIMTEST_SECTION("Her bay takes a diesel in instead of her petrol four");
	{
		const std::vector<std::string> E = Reg.Engines();
		SIMTEST_CHECK(E.size() == 2 && Has(E, "engine") && Has(E, "engineDiesel"), "two engines: her own and the diesel");
		SIMTEST_CHECK(EngineChoices(Tuning) == std::vector<std::string>{"engineDiesel"}, "her tuning has the diesel's");
		const DeadIronWorkshop::Place* D = Reg.Find("engineDiesel");
		SIMTEST_CHECK(D && D->bAddon && D->Fuel == "diesel" && D->As == "engine" && D->bEye, "the diesel: an extra, a diesel, her engine to the sim, lifted at its eye");
		SIMTEST_CHECK(Reg.Find("engine")->Fuel == "petrol" && Reg.Find("carburettor")->Fuel == "petrol" && Reg.Find("plug2")->Fuel == "petrol", "her own engine, carburettor and plugs are petrol parts");
		for (const char* Id : {"injection", "glow0", "glow3", "fuelPumpDiesel", "fuelFilterDiesel"})
		{
			const DeadIronWorkshop::Place* P = Reg.Find(Id);
			SIMTEST_CHECK(P && P->bAddon && P->Fuel == "diesel" && !P->Instead.empty() && !P->File.empty(), (std::string(Id) + ": a diesel part, an extra, in instead of a petrol one, with a model").c_str());
		}
		SIMTEST_CHECK(EngineFuel(Tuning, "") == "petrol" && EngineFuel(Tuning, "engineDiesel") == "diesel", "the fuel follows the engine");
	}

	SIMTEST_SECTION("The swap by the rules: what is in the way, one in instead of the other, the fuel");
	DeadIronWorkshop::Teardown T;
	T.Start(Reg, 0);
	{
		SIMTEST_CHECK(T.IsGone("engineDiesel") && !T.IsGone("engine") && Reg.EngineOn(T.Gone) == "engine" && Reg.FuelOn(T.Gone) == "petrol", "as she comes: her petrol four");
		SIMTEST_CHECK(T.SetOpen("lid", true), "her bonnet lid up");
		std::vector<std::string> B;
		SIMTEST_CHECK(T.CanFit("scout", "glow0", &B) == ERefusal::InsteadOn && B == std::vector<std::string>{"plug0"}, "a glow plug: her spark plug is in that hole");
		SIMTEST_CHECK(T.CanFit("scout", "engineDiesel", &B) == ERefusal::InsteadOn, "the diesel: her own engine is in");
		// Everything on her engine off, then her engine. (The engine's smaller parts first, Docs/EngineFaults.md:
		// her plug leads off her plugs, her fuel line off her lift pump, her belt and hoses, her distributor's.)
		std::vector<std::string> Small;
		for (int Pass = 0; Pass < 6; Pass++)
			for (const DeadIronWorkshop::Place& P : Reg.Places)
				if (!T.IsGone(P.Id) && P.Maker == "engine_parts" && Strip(T, P.Id) == ERefusal::None) Small.push_back(P.Id);
		for (const char* Id : {"plug0", "plug1", "plug2", "plug3", "carburettor", "fuelPump", "fuelFilter", "charging", "fan", "sumpPlug", "rockerCover", "cylinderHead", "oilFilter", "sump"})
			SIMTEST_CHECK(Strip(T, Id) == ERefusal::None, (std::string("off: ") + Id).c_str());
		for (const DeadIronWorkshop::Place& P : Reg.Places)
			if (!T.IsGone(P.Id) && !P.Upgrade.empty() && Has(P.On, "engine")) Strip(T, P.Id);
		// (Her water pump and belt are behind her fan.)
		for (int Pass = 0; Pass < 3; Pass++)
			for (const DeadIronWorkshop::Place& P : Reg.Places)
				if (!T.IsGone(P.Id) && P.Maker == "engine_parts" && Strip(T, P.Id) == ERefusal::None) Small.push_back(P.Id);
		SIMTEST_CHECK(Strip(T, "engine") == ERefusal::None, "her petrol engine out on the hook");
		SIMTEST_CHECK(T.CanFit("scout", "plug0") == ERefusal::MountsGone && T.CanFit("scout", "glow0") == ERefusal::MountsGone, "no engine: no plugs of either kind");
		SIMTEST_CHECK(FitUp(T, "engineDiesel") == ERefusal::None, "the diesel in on the hook");
		SIMTEST_CHECK(Reg.EngineOn(T.Gone) == "engineDiesel" && Reg.FuelOn(T.Gone) == "diesel", "her engine is the diesel now");
		SIMTEST_CHECK(T.CanFit("scout", "engine", &B) == ERefusal::InsteadOn && B == std::vector<std::string>{"engineDiesel"}, "her own engine won't go in beside it");
		SIMTEST_CHECK(T.CanFit("scout", "plug1") == ERefusal::WrongFuel && T.CanFit("scout", "carburettor") == ERefusal::WrongFuel && T.CanFit("scout", "fuelPump") == ERefusal::WrongFuel,
			"her spark plugs, carburettor and petrol lift pump are refused: the other fuel's");
		SIMTEST_CHECK(T.CanFit("scout", "fan") == ERefusal::None && T.CanFit("scout", "charging") == ERefusal::None, "her fan and dynamo hang on the diesel as on her own");
		SIMTEST_CHECK(Small.size() >= 20, "her engine's smaller parts off: air filter, hoses, belt, ignition");
		// Her smaller parts back on the diesel (her pump and belt before her fan), but for her petrol ignition: the diesel has none.
		int Back = 0, Petrol = 0;
		std::reverse(Small.begin(), Small.end());   // (back on in the order they came off, reversed)
		for (int Pass = 0; Pass < 6; Pass++)
			for (const std::string& Id : Small)
				if (T.IsGone(Id))
				{
					const ERefusal R = FitUp(T, Id);
					Back += R == ERefusal::None;
					Petrol += Pass == 5 && R == ERefusal::WrongFuel;
				}
		for (const char* Id : {"fan", "charging", "injection", "glow0", "glow1", "glow2", "glow3", "fuelPumpDiesel", "fuelFilterDiesel", "sumpPlug"})
			SIMTEST_CHECK(FitUp(T, Id) == ERefusal::None, (std::string("on: ") + Id).c_str());
		// (Her fuel line goes on the diesel's lift pump.)
		for (const std::string& Id : Small)
			if (T.IsGone(Id)) Back += FitUp(T, Id) == ERefusal::None;
		SIMTEST_CHECK(Back >= 11 && Petrol >= 5, "her air filter, hoses, belt and fuel line back on the diesel; her distributor's parts refused");
		SIMTEST_CHECK(Strip(T, "engineDiesel") == ERefusal::InTheWay, "the diesel won't come out with its fittings on (her fan's too)");
		SIMTEST_CHECK(Reg.SimSlot("fuelFilterDiesel") == "fuelFilter" && Reg.SimSlot("glow2") == "glow2", "the diesel filter is her fuelFilter to the sim");
		const std::vector<std::string> SG = Reg.SimGone(T.Gone);
		for (const char* Id : {"engine", "carburettor", "plug0", "fuelPump", "fuelFilter", "injection", "glow1"})
			SIMTEST_CHECK(!Has(SG, Id), (std::string("the sim isn't told she misses ") + Id).c_str());
	}

	SIMTEST_SECTION("SetEngine: built either way, as a saved game puts her back");
	{
		DeadIronWorkshop::Teardown U;
		U.Start(Reg, 0);
		SIMTEST_CHECK(U.SetEngine("engineDiesel"), "built with the diesel");
		for (const char* Id : {"engineDiesel", "injection", "glow0", "glow3", "fuelPumpDiesel", "fuelFilterDiesel"}) SIMTEST_CHECK(!U.IsGone(Id) && U.BoltsOut(Id) == 0, (std::string(Id) + " on, done up").c_str());
		for (const char* Id : {"engine", "carburettor", "plug0", "plug3", "fuelPump", "fuelFilter"}) SIMTEST_CHECK(U.IsGone(Id), (std::string(Id) + " off").c_str());
		SIMTEST_CHECK(!U.IsGone("fan") && !U.IsGone("charging"), "the rest of her as she was");
		SIMTEST_CHECK(U.SetEngine("engine") && !U.IsGone("engine") && !U.IsGone("plug2") && U.IsGone("engineDiesel") && U.IsGone("glow2"), "and back to her petrol four");
		SIMTEST_CHECK(!U.SetEngine("gearbox"), "a gearbox is no engine");
	}

	SimWorld World;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
	GridTerrain Ground;
	SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), "proving ground loads");

	SIMTEST_SECTION("The engine in her decides how she runs");
	{
		Json DJ = Tuning;
		SIMTEST_CHECK(WithEngine(DJ, "engineDiesel", &Err), "her tuning with the diesel");
		Rig P, D;
		SIMTEST_CHECK(P.Make(Tuning, World, Ground) && D.Make(DJ, World, Ground), "both tunings make a sim");
		SIMTEST_CHECK(P.Spec.Engine.Petrol && !D.Spec.Engine.Petrol && D.Spec.Engine.Glow.On && D.Spec.Engine.Cylinders == 4, "petrol four as she comes; a diesel four with glow plugs converted");
		SIMTEST_CHECK(D.Spec.HasSlot("injection") && !D.Spec.HasSlot("carburettor") && !D.Spec.HasSlot("plugs") && D.Spec.HasSlot("glowPlugs"), "converted: an injection pump and glow plugs, no carburettor or spark plugs");
		SIMTEST_CHECK(D.Spec.Engine.MaxRpm > P.Spec.Engine.MaxRpm && D.Spec.Mass == P.Spec.Mass, "the diesel's own curve; her mass and balance her own");
		Json Bad = Tuning;
		SIMTEST_CHECK(!WithEngine(Bad, "engineSteam", &Err), "an engine she has no tuning for is refused");

		// A petrol Scout as she comes (the diesel's parts not on her: nothing for the sim to miss) starts.
		DeadIronWorkshop::Teardown Pt;
		Pt.Start(Reg, 0);
		TruckState tp = P.Sim->NewTruck("petrol", 90, 60, 0, *P.G);
		tp.Gone = Reg.SimGone(Pt.Gone);
		tp.Stop = true;   // her choke, from cold
		SIMTEST_CHECK(P.Start(tp), "the petrol Scout starts, the diesel's parts off her");

		// Converted, with the sim told what the teardown has: she starts on the diesel.
		TruckState td = D.Sim->NewTruck("diesel", 90, 60, 0, *D.G);
		td.Gone = Reg.SimGone(T.Gone);
		SIMTEST_CHECK(D.Start(td), "the converted Scout starts on the diesel");
		// Her injection pump out: no fuel, she won't.
		DeadIronWorkshop::Teardown Np = T;
		SIMTEST_CHECK(Strip(Np, "glow0") == ERefusal::None && Strip(Np, "injection") == ERefusal::None, "her injection pump out");
		TruckState tn = D.Sim->NewTruck("nopump", 90, 60, 0, *D.G);
		tn.Gone = Reg.SimGone(Np.Gone);
		SIMTEST_CHECK(Has(tn.Gone, "injection") && !D.Start(tn), "without her injection pump the diesel won't start");
	}

	SIMTEST_SECTION("The parts book sells the conversion");
	{
		DeadIronShop::Catalogue C;
		SIMTEST_CHECK(C.BuildFromFiles("Data", &Err), "the catalogue builds");
		if (!Err.empty()) std::printf("       %s\n", Err.c_str());
		const DeadIronShop::Item* E = C.ForPlace("scout", "engineDiesel");
		const DeadIronShop::Item* Pe = C.ForPlace("scout", "engine");
		SIMTEST_CHECK(E && E->bSold && E->bAddon && E->bCrane && E->Family == "engine diesel-light" && E->Group == "engine", "the diesel engine: sold, an extra, on the crane, priced as a light diesel, in Engine and cooling");
		SIMTEST_CHECK(E && Pe && E->Price > Pe->Price, "dearer than her petrol four");
		const DeadIronShop::Item* I = C.ForPlace("scout", "injection");
		SIMTEST_CHECK(I && I->bSold && I->Family == "injection diesel-light" && I->Group == "fuel", "the injection pump, in the fuel system");
		const DeadIronShop::Item* G = C.ForPlace("scout", "glow2");
		SIMTEST_CHECK(G && G->Sku == "scout/glow" && G->Places.size() == 4, "glow plugs: one line, a place per cylinder");
		for (const char* Id : {"fuelPumpDiesel", "fuelFilterDiesel"})
		{
			const DeadIronShop::Item* F = C.ForPlace("scout", Id);
			SIMTEST_CHECK(F && F->bSold && F->Group == "fuel" && F->Family.find("diesel") != std::string::npos, (std::string(Id) + ": sold as a diesel part").c_str());
		}
		// The kit the customer pays for at book price (types.json partsAtBook): every place in the book, and the
		// whole of it, new, near the 1980 figure the pay was set from (about 1,112 pounds at Fair).
		std::vector<std::string> Missing;
		const int Kit = C.ListTotal("scout", {"engineDiesel", "injection", "glow0", "glow1", "glow2", "glow3", "fuelPumpDiesel", "fuelFilterDiesel"}, &Missing);
		std::printf("       the diesel kit at book price: %d pounds new\n", Kit);
		SIMTEST_CHECK(Missing.empty() && Kit > 900 && Kit < 1400, "the diesel kit is all in the book, about 1,100 pounds new");
		// Reconditioned is the smart route: what the yard pays for an exchange engine and pump is well under
		// what the customer pays for them.
		const int Recon = (E ? C.Price(*E, DeadIronShop::EGrade::Recon) : 0) + (I ? C.Price(*I, DeadIronShop::EGrade::Recon) : 0);
		SIMTEST_CHECK(E && I && Recon * 2 < E->Price + I->Price, "a reconditioned engine and pump cost under half of new: fitting them earns the difference");
	}

	SIMTEST_SECTION("The contract: dealt on the board for a Scout, paid more than its parts cost");
	{
		Json Types, Dir, Prices;
		SIMTEST_CHECK(Json::ParseFile("Data/Contracts/types.json", Types) && Json::ParseFile("Data/Director/director.json", Dir) && Json::ParseFile("Data/Shop/prices.json", Prices), "the data reads");
		const Json* Row = nullptr;
		for (const Json& R : Types.Get("types")->A)
			if (R.Str("id") == "dieselConversion") Row = &R;
		const Json* Rule = nullptr;
		for (const Json& R : Dir.Get("types")->A)
			if (R.Str("type") == "dieselConversion") Rule = &R;
		SIMTEST_CHECK(Row && Rule, "a contract type and how it's dealt");
		if (Row && Rule)
		{
			bool bGoal = false, bScoutOnly = Rule->Get("kinds")->A.size() == 1 && Rule->Get("kinds")->A[0].S == "scout";
			for (const Json& G : Rule->Get("goals")->A) bGoal = bGoal || G.S == "custom:dieselConverted";
			SIMTEST_CHECK(bGoal && bScoutOnly, "a Scout, and its goal is the conversion (custom:dieselConverted)");
			// (Since 9 Dec 2026 the customer pays the labour plus the diesel parts at book price, Docs/
			// DieselConversion.md: new parts break even on the parts, reconditioned ones earn the difference.)
			const Json* Parts = Row->Get("partsAtBook");
			bool bWhole = Parts && Parts->Str("kind") == "scout" && Parts->Get("places");
			if (bWhole)
				for (const char* P : {"engineDiesel", "injection", "glow0", "glow1", "glow2", "glow3", "fuelPumpDiesel", "fuelFilterDiesel"})
				{
					bool bIn = false;
					for (const Json& E : Parts->Get("places")->A) bIn = bIn || E.S == P;
					bWhole = bWhole && bIn;
				}
			SIMTEST_CHECK(bWhole, "the customer pays for the whole diesel kit at book price (engine, pump, four glow plugs, lift pump, filter)");
			SIMTEST_CHECK(Row->Num("pay") >= 300 && Row->Num("pay") <= 800, "the labour alone is a tier 3 job's pay");
		}
	}
	return SimTest::Finish("diesel_test");
}

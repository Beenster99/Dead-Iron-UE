// Oil changes and coolant flushes (Source/DeadIron/Sim/Fix/Drain): her oil and coolant wear as she runs,
// worn oil wears her engine and goes for her rings, worn coolant furs her radiator; topping up only mixes
// fresh with old; her sump plug out and her radiator's tap open drain her, and what runs out is counted
// for the tub under her. Run from the repository root (ctest does). Docs/Fix.md "Oil changes and coolant
// flushes".
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "Fix/Drain.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "simtest.h"

using namespace DeadIronSim;
using namespace DeadIronFix;

namespace
{
struct Flat : ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0.05; }
	int Surface(double, double) const override { return SurfaceHard; }
};

struct Rig
{
	VehicleSpec Spec;
	SimWorld World;
	FixSpec Fix;
	Flat Ground;
	std::unique_ptr<TruckSim> Sim;
	TruckState T;
	FixState F;

	bool Load(const char* Kind)
	{
		std::string E;
		const std::string Path = std::string("Data/Sim/Vehicles/") + Kind + ".json";
		if (!VehicleSpec::LoadFile(Path, Spec, &E) || !SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E) ||
			!FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E))
		{
			std::printf("  can't load %s: %s\n", Kind, E.c_str());
			return false;
		}
		Sim = std::make_unique<TruckSim>(Spec, World);
		T = Sim->NewTruck("truck-1", 0, 0, 0, Ground);
		return true;
	}
	// Seconds of her model at 60 Hz, with the fixing's own steps each tick (as the game runs them).
	Drained Run(double Seconds)
	{
		Drained Sum;
		const int Ticks = int(Seconds * 60 + 0.5);
		for (int k = 0; k < Ticks; k++)
		{
			for (int s = 0; s < 4; s++) Sim->Step(T, 1.0 / 240, Ground);
			StepFix(Fix, T, F);
			StepFluidAge(Fix, T, 1.0 / 60);
			const Drained D = StepDrain(Fix, T, F, 1.0 / 60);
			Sum.Oil += D.Oil;
			Sum.Coolant += D.Coolant;
		}
		return Sum;
	}
	bool Start()
	{
		T.Master = true;
		T.Stop = false;
		T.Starter = true;
		for (int k = 0; k < 10 * 60 && !T.Engine.Running; k++) Run(1.0 / 60);
		T.Starter = false;
		Run(2);
		return T.Engine.Running;
	}
	// Hours of running at her idle, the fixing's ageing only (the truck sim's steps are too many for hours).
	void Age(double Hours)
	{
		T.Engine.Running = true;
		T.Engine.Rpm = Spec.Engine.IdleRpm;
		for (int s = 0; s < int(Hours * 3600); s++) StepFluidAge(Fix, T, 1.0);
	}
};
} // namespace

int main()
{
	SIMTEST_SECTION("1. Her oil and coolant wear as she runs, and not standing");
	{
		Rig R;
		if (!SIMTEST_CHECK(R.Load("ranger"), "the Ranger loads")) return SimTest::Finish("drain_test");
		SIMTEST_CHECK(R.T.Systems.OilAge == 0 && R.T.Systems.CoolantAge == 0, "a new truck has fresh oil and coolant");
		R.Run(30);
		SIMTEST_CHECK(R.T.Systems.OilAge == 0, "standing, her oil doesn't wear");
		SIMTEST_CHECK(R.Start(), "she starts");
		R.Run(60);
		std::printf("    a minute's running: oil %.5f, coolant %.5f worn\n", R.T.Systems.OilAge, R.T.Systems.CoolantAge);
		SIMTEST_CHECK(R.T.Systems.OilAge > 0 && R.T.Systems.CoolantAge > 0, "running, both wear");
		SIMTEST_CHECK(R.T.Systems.OilAge > R.T.Systems.CoolantAge, "her oil wears faster than her coolant");
		Rig Idle, Fast;
		Idle.Load("ranger");
		Fast.Load("ranger");
		Idle.Age(0.5);
		Fast.T.Engine.Running = true;
		Fast.T.Engine.Rpm = Fast.Spec.Engine.IdleRpm * 2.5;
		for (int s = 0; s < 1800; s++) StepFluidAge(Fast.Fix, Fast.T, 1.0);
		SIMTEST_CHECK(Fast.T.Systems.OilAge > Idle.T.Systems.OilAge * 2, "worked hard, her oil wears faster than idling");
		Rig Long;
		Long.Load("ranger");
		Long.Age(3.0);
		std::printf("    three hours' idling: oil %.2f, coolant %.2f worn; %s\n", Long.T.Systems.OilAge, Long.T.Systems.CoolantAge, OilWords(OilDirt(Long.T)));
		SIMTEST_CHECK(Long.T.Systems.OilAge >= ChangeDue, "three hours' running and her oil is due a change");
		SIMTEST_CHECK(Long.T.Systems.CoolantAge < ChangeDue, "her coolant lasts longer");
		SIMTEST_CHECK(std::string(OilWords(0.95)).find("change") != std::string::npos && std::string(OilWords(0.05)).find("Clean") != std::string::npos,
			"the dipstick's oil says when it wants changing");
		SIMTEST_CHECK(std::string(CoolantWords(0.95)).find("flush") != std::string::npos, "the radiator's neck says when it wants flushing");
	}

	SIMTEST_SECTION("2. Worn oil is worse for her engine; worn coolant for her radiator");
	{
		Rig Clean, Dirty;
		Clean.Load("ranger");
		Dirty.Load("ranger");
		Dirty.T.Systems.OilAge = 0.95;
		Dirty.T.Systems.CoolantAge = 0.95;
		// (Kept worn: an hour's running on oil that is already spent.)
		Clean.Age(1.0);
		Dirty.Age(1.0);
		const double WearClean = Clean.T.PartWear("engine"), WearDirty = Dirty.T.PartWear("engine");
		std::printf("    an hour's running: engine wear %.4f on fresh oil, %.4f on spent; rings %.4f; radiator %.4f vs %.4f\n", WearClean, WearDirty,
			Dirty.T.FaultIn("engine", "compression"), Clean.T.PartWear("radiator"), Dirty.T.PartWear("radiator"));
		SIMTEST_CHECK(WearDirty > WearClean + 0.05, "on spent oil her engine wears far more");
		SIMTEST_CHECK(Dirty.T.FaultIn("engine", "compression") > 0.005 && Clean.T.FaultIn("engine", "compression") == 0, "long past due, her rings start to go");
		SIMTEST_CHECK(Dirty.T.PartWear("radiator") > Clean.T.PartWear("radiator"), "spent coolant furs her radiator");
		// The truck sim's own: worn oil thins her pressure (Dead Iron's oilAge sludge).
		Rig A, B;
		A.Load("ranger");
		B.Load("ranger");
		B.T.Systems.OilAge = 0.95;
		A.Start();
		B.Start();
		A.Run(20);
		B.Run(20);
		std::printf("    oil pressure at idle: %.2f bar fresh, %.2f bar spent\n", A.T.Systems.OilPressure, B.T.Systems.OilPressure);
		SIMTEST_CHECK(B.T.Systems.OilPressure < A.T.Systems.OilPressure - 0.2, "spent oil reads lower on her oil gauge");
	}

	SIMTEST_SECTION("3. The sump plug out drains her oil; the radiator's tap drains her coolant");
	{
		Rig R;
		R.Load("ranger");
		const double Litres = R.T.Systems.OilLevel * R.Fix.Tools.Sump;
		SIMTEST_CHECK(!SumpOpen(R.T), "with her plug in, her sump is shut");
		Drained D = R.Run(5);
		SIMTEST_CHECK(D.Oil == 0 && D.Coolant == 0, "nothing runs out of her shut");
		R.T.Loosened.push_back(SumpPlug);
		SIMTEST_CHECK(SumpOpen(R.T), "her plug undone, her sump is open");
		D = R.Run(10);
		const double First = D.Oil;
		D.Oil += R.Run(110).Oil;
		std::printf("    %.1f l in her sump: %.1f l in the first ten seconds, %.1f l in two minutes; %.3f left\n", Litres, First, D.Oil, R.T.Systems.OilLevel);
		SIMTEST_CHECK(First > 2.0, "it gushes out at first");
		SIMTEST_CHECK(std::fabs(D.Oil - Litres) < 0.05 && R.T.Systems.OilLevel <= 0.001, "in two minutes she has drained dry, every litre counted");
		// Out altogether (the plug in someone's hand), it runs out just the same.
		Rig G;
		G.Load("ranger");
		G.T.Gone.push_back(SumpPlug);
		SIMTEST_CHECK(SumpOpen(G.T) && G.Run(5).Oil > 1.0, "with her plug out of her, her oil runs out");
		// The radiator's tap.
		Rig W;
		W.Load("ranger");
		const double Water = W.T.Systems.Coolant * W.Fix.Tools.Radiator;
		SIMTEST_CHECK(SetRadTap(W.T, W.F, true) && W.F.bRadTap, "her radiator's tap opens by hand");
		SIMTEST_CHECK(!SetRadTap(W.T, W.F, true), "opening it again changes nothing");
		const Drained C = W.Run(150);
		std::printf("    %.1f l of coolant: %.1f l ran out in two and a half minutes\n", Water, C.Coolant);
		SIMTEST_CHECK(std::fabs(C.Coolant - Water) < 0.05 && W.T.Systems.Coolant <= 0.001 && C.Oil == 0, "her coolant all ran out at the tap, and no oil");
		SIMTEST_CHECK(SetRadTap(W.T, W.F, false), "the tap shuts");
		Rig X;
		X.Load("ranger");
		X.T.Gone.push_back("radiator");
		SIMTEST_CHECK(!SetRadTap(X.T, X.F, true), "no radiator, no tap to open");
		// Her engine out of her: her plug stays with it, nothing runs out of her.
		Rig N;
		N.Load("ranger");
		N.T.Gone.push_back("engine");
		N.T.Gone.push_back(SumpPlug);
		SIMTEST_CHECK(!SumpOpen(N.T), "her engine out, there's no sump to drain");
	}

	SIMTEST_SECTION("4. Topping up only mixes fresh with old; drained and filled afresh she is clean");
	{
		Rig Top;
		Top.Load("ranger");
		Top.T.Systems.OilAge = 0.9;
		Top.T.Systems.OilLevel = 0.6;
		Top.F.bOilCap = true;
		Pour(Top.Fix, Top.T, Top.F, "engineOil", 5);
		std::printf("    topped up from 0.6 with fresh: her oil %.2f worn\n", Top.T.Systems.OilAge);
		SIMTEST_CHECK(Top.T.Systems.OilAge > 0.5, "topped up, her oil is still mostly the old");
		Rig Ch;
		Ch.Load("ranger");
		Ch.T.Systems.OilAge = 0.9;
		Ch.T.Loosened.push_back(SumpPlug);
		Ch.Run(150);
		Ch.T.Loosened.clear();
		Ch.F.bOilCap = true;
		double In = 0;
		for (int k = 0; k < 4; k++) In += Pour(Ch.Fix, Ch.T, Ch.F, "engineOil", 5);
		std::printf("    drained and filled with %.1f l: level %.2f, %.3f worn\n", In, Ch.T.Systems.OilLevel, Ch.T.Systems.OilAge);
		SIMTEST_CHECK(Ch.T.Systems.OilLevel > 0.99 && Ch.T.Systems.OilAge < 0.01, "drained and filled afresh, her oil is clean");
		Rig Fl;
		Fl.Load("ranger");
		Fl.T.Systems.CoolantAge = 0.9;
		SetRadTap(Fl.T, Fl.F, true);
		Fl.Run(150);
		SetRadTap(Fl.T, Fl.F, false);
		Fl.F.bRadCap = true;
		Fl.F.bBonnetOpen = true;
		for (int k = 0; k < 2; k++) Pour(Fl.Fix, Fl.T, Fl.F, "water", 10);
		SIMTEST_CHECK(Fl.T.Systems.Coolant > 0.99 && Fl.T.Systems.CoolantAge < 0.01, "flushed and filled afresh, her coolant is clean");
		Rig Tw;
		Tw.Load("ranger");
		Tw.T.Systems.CoolantAge = 0.9;
		Tw.T.Systems.Coolant = 0.7;
		Tw.F.bRadCap = true;
		Pour(Tw.Fix, Tw.T, Tw.F, "water", 10);
		SIMTEST_CHECK(Tw.T.Systems.CoolantAge > 0.5, "topped up, her coolant is still mostly the old");
	}

	SIMTEST_SECTION("5. Every kind with an engine has her sump plug and drain points");
	{
		Json Index, Points;
		std::string E;
		SIMTEST_CHECK(Json::ParseFile("Data/Vehicles/index.json", Index, &E) && Json::ParseFile("Data/Fix/drains.json", Points, &E), "the index and Data/Fix/drains.json load");
		int Kinds = 0;
		if (const Json* K = Index.Get("kinds"))
			for (const auto& KV : K->O)
			{
				const std::string Kind = KV.first;
				Json Sim, V;
				if (!Json::ParseFile("Data/Sim/Vehicles/" + Kind + ".json", Sim) || !Json::ParseFile("Data/Vehicles/" + Kind + "/vehicle.json", V)) continue;
				{
					const Json* Tr = Sim.Get("trailer");
					if ((Tr && Tr->IsObject()) || !Sim.Get("engine")) continue;
				}
				++Kinds;
				bool bPlug = false;
				if (const Json* Parts = V.Get("parts"))
					for (const Json& P : Parts->A)
						if (P.Str("id") == "sumpPlug") bPlug = P.Str("swap") == "sumpPlug" && !P.Bool("open") && P.Str("fixing") == "bolts";
				SIMTEST_CHECK(bPlug, (Kind + " has a sump plug, got at from under her, undone with the torque wrench").c_str());
				const Json* Mine = Points.Get(Kind);
				const Json* At = Mine ? Mine->Get("sumpPlug") : nullptr;
				SIMTEST_CHECK(At && At->Size() == 3 && At->At(1) > 0.2 && At->At(1) < 1.4, (Kind + "'s oil runs out under her, above the ground").c_str());
				const Json* Tap = Mine ? Mine->Get("radiatorTap") : nullptr;
				SIMTEST_CHECK(Tap && Tap->Size() == 3, (Kind + " has a drain tap on her radiator").c_str());
			}
		SIMTEST_CHECK(Kinds >= 8, "all eight kinds with engines checked");
	}
	return SimTest::Finish("drain_test");
}

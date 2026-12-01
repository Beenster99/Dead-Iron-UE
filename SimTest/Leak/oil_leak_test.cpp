// Oil you can trace (Docs/OilLeaks.md; the fault-finding plan's stage D3L): her six oil leaks, each by its
// own rule, add up to what her oil level loses; the rear seal's oil makes her clutch slip and the head
// gasket's turns her coolant to sludge; an old save's single engine leak becomes a sump gasket leak; and
// each leak's oil runs down her pieces (Data/Leaks/oil_sources.json) to a drip, fresh and then grime, until
// the rag or the degreaser takes it off. Run from the repository root (ctest does).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>

#include "Fix/Faults.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Leak/Drips.h"
#include "Leak/OilRuns.h"
#include "Vehicle/EngineModel.h"
#include "Vehicle/OilLeaks.h"
#include "Vehicle/Truck.h"
#include "simtest.h"

using namespace DeadIronSim;
using namespace DeadIronFix;
using namespace DeadIronLeak;
namespace OL = DeadIronSim::OilLeaks;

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
	std::string Id;
	VehicleSpec Spec;
	SimWorld World;
	FixSpec Fix;
	Flat Ground;
	std::unique_ptr<TruckSim> Sim;
	TruckState T;
	FixState F;
	std::mt19937 Rng{4242};

	bool Load(const char* Kind)
	{
		Id = Kind;
		std::string E;
		const std::string Path = std::string("Data/Sim/Vehicles/") + Kind + ".json";
		if (!VehicleSpec::LoadFile(Path, Spec, &E) || !SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E) ||
			!FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E))
		{
			std::printf("  can't load %s: %s\n", Kind, E.c_str());
			return false;
		}
		Sim = std::make_unique<TruckSim>(Spec, World);
		return true;
	}
	void New()
	{
		T = Sim->NewTruck("truck-1", 0, 0, 0, Ground);
		std::uniform_real_distribution<double> U(0, 1);
		DealCondition(T, F, Fix, "healthy", [this, U]() mutable { return U(Rng); });
		T.Systems.OilLevel = 1;
		T.Systems.Coolant = 1;
	}
	void Tick()
	{
		T.Events = 0;
		for (int s = 0; s < 4; s++) Sim->Step(T, 1.0 / 240, Ground);
		StepFix(Fix, T, F);
	}
	bool Start(double Seconds = 12)
	{
		T.Master = true;
		T.Stop = false;
		T.Starter = true;
		for (int k = 0; k < int(Seconds * 60) && !T.Engine.Running; k++) Tick();
		T.Starter = false;
		for (int k = 0; k < 60; k++) Tick();
		return T.Engine.Running;
	}
	void ClearLeaks()
	{
		for (int W = 0; W < OL::Count; ++W)
		{
			T.SetFault(OL::SlotOf(W), "leak", 0);
			T.SetFault(OL::SlotOf(W), "loose", 0);
		}
	}
};

std::string S(const std::string& A, const char* B) { return A + ": " + B; }
} // namespace

int main()
{
	SIMTEST_SECTION("Six leaks, each by its own rule");
	const char* const Split[] = {"ranger", "carrier", "surveyor", "scout", "drover", "colossus", "wayfarer"};
	for (const char* Kind : Split)
	{
		Rig R;
		if (!SIMTEST_CHECK(R.Load(Kind), (std::string(Kind) + " loads").c_str())) continue;
		bool Every = true;
		for (int W = 0; W < OL::Count; ++W) Every = Every && OL::Has(R.Spec, W);
		SIMTEST_CHECK(Every, S(R.Id, "she has all six pieces that leak").c_str());
		R.New();
		SIMTEST_CHECK(OL::Total(R.Spec, R.T) == 0, S(R.Id, "healthy, no oil leaks").c_str());
		// Standing, cold: the plug, the sump gasket and (a little) the cover weep; the filter, the seal and the
		// head gasket only leak with her running.
		double Standing[OL::Count] = {};
		for (int W = 0; W < OL::Count; ++W)
		{
			R.ClearLeaks();
			R.T.SetFault(OL::SlotOf(W), "leak", 1);
			Standing[W] = OL::ShareOf(R.Spec, R.T, W);
			SIMTEST_NEAR(OL::Total(R.Spec, R.T), Standing[W], 1e-12, S(R.Id, "one leak at a time: the total is that leak's").c_str());
		}
		SIMTEST_CHECK(Standing[OL::SumpPlug] > 0 && Standing[OL::SumpGasket] > 0 && Standing[OL::Cover] > 0,
			S(R.Id, "standing, her sump plug, sump gasket and rocker cover weep").c_str());
		SIMTEST_CHECK(Standing[OL::Filter] == 0 && Standing[OL::RearSeal] == 0 && Standing[OL::HeadGasket] == 0,
			S(R.Id, "standing, her filter, rear seal and head gasket are dry").c_str());
		// Hot: the sump plug and gasket weep more.
		R.ClearLeaks();
		R.T.SetFault("sumpPlug", "leak", 1);
		const double Cold = OL::ShareOf(R.Spec, R.T, OL::SumpPlug);
		R.T.Systems.Temp = 90;
		SIMTEST_CHECK(OL::ShareOf(R.Spec, R.T, OL::SumpPlug) > Cold * 2, S(R.Id, "a hot sump plug weeps more than a cold one").c_str());
		R.T.SetFault("sumpPlug", "leak", 0);
		R.T.SetFault("sumpPlug", "loose", 0.5);
		SIMTEST_CHECK(OL::ShareOf(R.Spec, R.T, OL::SumpPlug) > 0, S(R.Id, "a loose plug weeps too").c_str());
		R.T.Gone.push_back("sumpPlug");
		SIMTEST_CHECK(OL::ShareOf(R.Spec, R.T, OL::SumpPlug) == 0, S(R.Id, "with the plug out, it isn't the plug's leak").c_str());
		R.T.Gone.clear();
		R.T.Systems.Temp = 15;
		// Running.
		R.ClearLeaks();
		if (!SIMTEST_CHECK(R.Start(), S(R.Id, "starts").c_str())) continue;
		double Running[OL::Count] = {};
		for (int W = 0; W < OL::Count; ++W)
		{
			R.ClearLeaks();
			R.T.SetFault(OL::SlotOf(W), "leak", 1);
			Running[W] = OL::ShareOf(R.Spec, R.T, W);
		}
		bool AllRun = true;
		for (int W = 0; W < OL::Count; ++W) AllRun = AllRun && Running[W] > 0;
		SIMTEST_CHECK(AllRun, S(R.Id, "running, every one of the six leaks").c_str());
		SIMTEST_CHECK(Running[OL::Cover] > Standing[OL::Cover] * 3, S(R.Id, "the rocker cover leaks far more running").c_str());
		// The filter goes with her oil pressure; the cover with her revs; the head gasket with her load.
		R.ClearLeaks();
		R.T.SetFault("oilFilter", "leak", 1);
		const double P0 = R.T.Systems.OilPressure;
		R.T.Systems.OilPressure = P0 * 0.2;
		const double LowP = OL::ShareOf(R.Spec, R.T, OL::Filter);
		R.T.Systems.OilPressure = P0;
		SIMTEST_CHECK(LowP < Running[OL::Filter], S(R.Id, "the filter weeps less with less oil pressure").c_str());
		R.ClearLeaks();
		R.T.SetFault("cylinderHead", "leak", 1);
		R.T.HandThrottle = 1;
		SIMTEST_CHECK(OL::ShareOf(R.Spec, R.T, OL::HeadGasket) > Running[OL::HeadGasket] * 2, S(R.Id, "the head gasket lets more by under load").c_str());
		R.T.HandThrottle = 0;
		// Every litre gone from her sump is a litre the drips let out (Sim/Leak), with all six at once.
		R.ClearLeaks();
		for (int W = 0; W < OL::Count; ++W) R.T.SetFault(OL::SlotOf(W), "leak", 0.5);
		const double Sump = R.Fix.Tools.Sump;
		SIMTEST_NEAR(OilLeakShare(R.Spec, R.T), OL::Total(R.Spec, R.T), 1e-12, S(R.Id, "her oil level falls by the six leaks' total").c_str());
		const double Before = R.T.Systems.OilLevel * Sump;
		double Dripped = 0;
		for (int k = 0; k < 60 * 30; ++k)
		{
			Dripped += RatesOf(R.Spec, R.T, Sump, R.Fix.Tools.Radiator, 0.3)[EFluid::Oil] / 60;
			R.Tick();
		}
		const double Gone = Before - R.T.Systems.OilLevel * Sump;
		SIMTEST_CHECK(Gone > 0.005, S(R.Id, "half a minute running with all six, her oil goes down").c_str());
		SIMTEST_NEAR(Dripped, Gone, Gone * 0.03 + 1e-5, S(R.Id, "the oil dripped is the oil gone").c_str());
	}

	SIMTEST_SECTION("Where the oil goes");
	{
		Rig R;
		if (R.Load("ranger"))
		{
			R.New();
			const char* Clutch = OL::ClutchSlot(R.Spec);
			SIMTEST_NEAR(OL::ClutchGrip(R.Spec, R.T), 1, 1e-12, "a dry clutch grips fully");
			R.T.SetFault("rearSeal", "leak", 1);
			// Standing: the seal is dry, so no oil reaches the clutch.
			for (int k = 0; k < 600; ++k) R.Tick();
			SIMTEST_CHECK(R.T.FaultIn(Clutch, "oily") == 0, "a leaking rear seal standing still oils nothing");
			if (R.Start())
			{
				for (int k = 0; k < 60 * 120; ++k) R.Tick();
				const double Oily = R.T.FaultIn(Clutch, "oily");
				SIMTEST_CHECK(Oily > 0, "two minutes running with the rear seal gone, her clutch is oily");
				SIMTEST_CHECK(OL::ClutchGrip(R.Spec, R.T) < 1, "and grips less");
			}
			R.T.SetFault(Clutch, "oily", 1);
			SIMTEST_NEAR(OL::ClutchGrip(R.Spec, R.T), 1 - OL::OilyGripLoss, 1e-12, "a soaked plate holds 45 % of its torque");
		}
	}
	{
		Rig R;
		if (R.Load("drover"))
		{
			R.New();
			R.T.SetFault("cylinderHead", "leak", 1);
			if (R.Start())
			{
				R.T.HandThrottle = 0.6;
				for (int k = 0; k < 60 * 60; ++k) R.Tick();
				SIMTEST_CHECK(R.T.Systems.OilInCoolant > 0.01, "a minute working with the head gasket gone, oil in her coolant");
				R.T.Systems.Coolant = 0;
				R.Tick();
				SIMTEST_CHECK(R.T.Systems.OilInCoolant == 0, "drained right out, the sludge goes with her water");
			}
		}
	}

	SIMTEST_SECTION("Old saves and whole engines");
	{
		Rig R;
		if (R.Load("ranger"))
		{
			R.New();
			R.T.SetFault("engine", "leak", 0.7);
			R.Tick();
			SIMTEST_NEAR(R.T.FaultIn("sump", "leak"), 0.7, 1e-12, "an old save's engine leak becomes her sump gasket's");
			SIMTEST_CHECK(R.T.FaultIn("engine", "leak") == 0, "and the engine's own is gone");
			const FaultDef* Old = FaultById("oilLeak");
			SIMTEST_CHECK(Old && !FaultApplies(*Old, R.Spec), "a split engine is never dealt the whole engine's leak");
		}
		Rig Th;
		if (Th.Load("thane"))
		{
			Th.New();
			const FaultDef* Old = FaultById("oilLeak");
			SIMTEST_CHECK(Old && FaultApplies(*Old, Th.Spec), "the Thane's whole engine still has its single leak");
			SIMTEST_CHECK(OL::Has(Th.Spec, OL::SumpPlug) && !OL::Has(Th.Spec, OL::Cover), "and her sump plug, but no rocker cover of its own");
			Th.T.SetFault("engine", "leak", 0.5);
			Th.Tick();
			SIMTEST_NEAR(Th.T.FaultIn("engine", "leak"), 0.5, 1e-12, "her engine leak stays her engine's");
		}
	}

	SIMTEST_SECTION("Each fault deals and shows");
	{
		Rig R;
		if (R.Load("ranger"))
		{
			for (int W = 0; W < OL::Count; ++W)
			{
				const FaultDef* D = FaultById(OL::FaultOf(W));
				if (!SIMTEST_CHECK(D != nullptr, (std::string(OL::FaultOf(W)) + " is a fault").c_str())) continue;
				SIMTEST_CHECK(D->bModelled && FaultApplies(*D, R.Spec), (std::string(OL::FaultOf(W)) + " can be had on the Ranger").c_str());
				R.New();
				SIMTEST_CHECK(D->Present(R.T, R.F, R.Fix) == 0, (std::string(OL::FaultOf(W)) + ": not there on a sound truck").c_str());
				std::mt19937 G(W + 1);
				std::uniform_real_distribution<double> U(0, 1);
				D->Deal(R.T, R.F, R.Fix, [&]() { return U(G); });
				SIMTEST_CHECK(D->Present(R.T, R.F, R.Fix) > 0.3, (std::string(OL::FaultOf(W)) + ": dealt, there").c_str());
				const auto Now = FaultsOf(R.T, R.F, R.Fix);
				SIMTEST_CHECK(std::find(Now.begin(), Now.end(), std::string(OL::FaultOf(W))) != Now.end(), (std::string(OL::FaultOf(W)) + ": named among her faults").c_str());
			}
		}
	}

	SIMTEST_SECTION("Her oil runs down her pieces");
	std::map<std::string, KindOil> Oil;
	std::string Error;
	SIMTEST_CHECK(LoadOilSourcesFile("Data/Leaks/oil_sources.json", Oil, &Error), "Data/Leaks/oil_sources.json loads");
	if (!Error.empty()) std::printf("  %s\n", Error.c_str());
	const V3 Level{0, -1, 0};
	for (const char* Kind : Split)
	{
		auto It = Oil.find(Kind);
		if (!SIMTEST_CHECK(It != Oil.end(), (std::string(Kind) + " has her oil sources").c_str())) continue;
		const KindOil& K = It->second;
		const std::string Id = Kind;
		bool AllHave = true, AllDown = true, AllOnHer = true, StartsOnOwn = true;
		const auto Runs = TraceAll(K, Level);
		for (int W = 0; W < OL::Count; ++W)
		{
			AllHave = AllHave && K.Has[W] && !Runs[W].Segs.empty();
			if (Runs[W].Segs.empty()) continue;
			const V3 Top = K.Leaks[W].At;
			AllDown = AllDown && Runs[W].Drip.y <= Top.y + 1e-6 && Runs[W].Drip.y > 0.1;
			for (const RunSeg& G : Runs[W].Segs) AllOnHer = AllOnHer && (K.Box(G.Part) != nullptr || G.Part == "sumpPlug");
			const auto Wet = PartsWet(Runs[W]);
			// (The rear seal's oil comes out on the block behind the bellhousing.)
			// (The rear seal has no box: its oil comes out on the back of her crankcase.)
			const std::string Own = W == OL::SumpPlug ? "sumpPlug" : OL::SlotOf(W);
			StartsOnOwn = StartsOnOwn && !Wet.empty() && (Wet.front() == Own || W == OL::RearSeal);
		}
		SIMTEST_CHECK(AllHave, S(Id, "every one of her six leaks has a run").c_str());
		SIMTEST_CHECK(AllDown, S(Id, "every run drips from below where it starts, above the ground").c_str());
		SIMTEST_CHECK(AllOnHer, S(Id, "every run is on her own pieces").c_str());
		SIMTEST_CHECK(StartsOnOwn, S(Id, "every run starts on its own leaking piece").c_str());
		// The rocker cover's oil wets the cover first and runs on down her engine.
		// (The Wayfarer's left bank leans out over her vee: its cover's oil drips off the cover's outer foot.)
		const bool Upright = Id != "wayfarer";
		const auto Cover = PartsWet(Runs[OL::Cover]);
		SIMTEST_CHECK(!Cover.empty() && Cover[0] == "rockerCover" && (!Upright || Cover.size() >= 3),
			S(Id, "a rocker cover leak wets the cover (and on an upright engine, runs on down her head and block)").c_str());
		SIMTEST_CHECK(K.Box("rockerCover") && Runs[OL::Cover].Drip.y <= K.Box("rockerCover")->Lo.y + 1e-6, S(Id, "and drips from no higher than the cover's foot").c_str());
		const auto Head = PartsWet(Runs[OL::HeadGasket]);
		SIMTEST_CHECK(std::find(Head.begin(), Head.end(), "cylinderHead") != Head.end() &&
				(!Upright || std::find(Head.begin(), Head.end(), "engine") != Head.end()),
			S(Id, "a head gasket leak wets the head (and the block, at their joint)").c_str());
		bool Shares = true;
		for (const RunSeg& G : Runs[OL::Cover].Segs) Shares = Shares && G.From >= 0 && G.To <= 1 + 1e-9 && G.From <= G.To;
		SIMTEST_CHECK(Shares, S(Id, "each stretch knows its share of the run").c_str());
		// On a slope, the oil runs another way (one way or another of the four she can lean).
		if (Upright)
		{
			bool Other = false;
			for (const V3& L : {V3{0.5, -0.85, 0}, V3{-0.5, -0.85, 0}, V3{0, -0.85, 0.5}, V3{0, -0.85, -0.5}})
			{
				const auto Leaning = TraceRun(K, OL::Cover, L * (1 / std::sqrt(L.Dot(L))));
				Other = Other || std::fabs(Leaning.Drip.x - Runs[OL::Cover].Drip.x) > 0.01 || std::fabs(Leaning.Drip.z - Runs[OL::Cover].Drip.z) > 0.01;
			}
			SIMTEST_CHECK(Other, S(Id, "leaning her over sends the rocker cover's oil down another way").c_str());
		}
	}
	{
		auto It = Oil.find("ranger");
		if (It != Oil.end())
		{
			const KindOil& K = It->second;
			const auto Cover = PartsWet(TraceRun(K, OL::Cover, Level));
			SIMTEST_CHECK(std::find(Cover.begin(), Cover.end(), "cylinderHead") != Cover.end() && std::find(Cover.begin(), Cover.end(), "engine") != Cover.end(),
				"the Ranger's rocker cover oil wets her cover, her head and her block");
		}
	}

	SIMTEST_SECTION("Fresh oil, grime, the rag and the degreaser");
	{
		auto It = Oil.find("ranger");
		if (It != Oil.end())
		{
			const KindOil& K = It->second;
			const auto Runs = TraceAll(K, Level);
			OilWetSpec Spec;
			OilWet W;
			SIMTEST_CHECK(!W.Any() && HighestFresh(K, W, Runs).empty(), "clean, nothing is wet");
			std::array<double, OilLeakCount> Out{};
			Out[OL::Cover] = 0.005;
			double Was = 0;
			bool Grows = true;
			for (int k = 0; k < 20; ++k)
			{
				StepOilWet(Spec, W, Out, 0.01);
				Grows = Grows && W.Fresh[OL::Cover] > Was;
				Was = W.Fresh[OL::Cover];
			}
			SIMTEST_CHECK(Grows && W.Fresh[OL::Cover] > 0.6 && W.Fresh[OL::Cover] < 1, "fresh oil creeps down the run as more is let out");
			SIMTEST_CHECK(FreshOn(W, Runs, "rockerCover") && !GrimeOn(W, Runs, "rockerCover"), "the cover is wet with fresh oil, no grime yet");
			SIMTEST_CHECK(HighestFresh(K, W, Runs) == "rockerCover", "the highest wet part is the rocker cover");
			// Standing dry for a day: the fresh oil cakes into grime.
			Out = {};
			for (int h = 0; h < 24; ++h) StepOilWet(Spec, W, Out, 1);
			SIMTEST_CHECK(W.Fresh[OL::Cover] < 0.01 && W.Grime[OL::Cover] > 0.5, "a day standing, it has dried to grime");
			SIMTEST_CHECK(!FreshOn(W, Runs, "rockerCover") && GrimeOn(W, Runs, "rockerCover"), "the cover is grimy, not wet");
			// Two leaks: the sump gasket too. The highest fresh is the higher leak's piece.
			W = OilWet();
			Out[OL::Cover] = 0.01;
			Out[OL::SumpGasket] = 0.01;
			StepOilWet(Spec, W, Out, 0.01);
			SIMTEST_CHECK(HighestFresh(K, W, Runs) == "rockerCover", "with two leaks, the highest wet is the higher one");
			SIMTEST_CHECK(Wipe(W, Runs, "rockerCover"), "the rag on the cover wipes something");
			SIMTEST_CHECK(W.Fresh[OL::Cover] == 0 && W.Fresh[OL::SumpGasket] > 0, "the rag on the cover takes the cover's run, not the sump gasket's");
			SIMTEST_CHECK(HighestFresh(K, W, Runs) == "sump", "then the highest wet is the sump gasket");
			SIMTEST_CHECK(!Wipe(W, Runs, "rockerCover"), "wiping a clean part wipes nothing");
			// Wiped clean, and a minute's running: the top of the fresh oil is the leak.
			Out = {};
			Out[OL::Cover] = 0.0005;
			StepOilWet(Spec, W, Out, 0.02);
			SIMTEST_CHECK(HighestFresh(K, W, Runs) == "rockerCover", "after a wipe and a short run, the leak shows again at its own piece");
			DealOilWet(W, OL::Filter, 0.8, 0.9);
			SIMTEST_CHECK(W.Fresh[OL::Filter] > 0 && W.Grime[OL::Filter] > W.Fresh[OL::Filter] * 0.5, "an old found leak is grimy, and fresh at its top");
			const auto B = Pack(W);
			OilWet U;
			Unpack(B.data(), int(B.size()), U);
			bool Same = true;
			for (int I = 0; I < OilLeakCount; ++I) Same = Same && std::fabs(U.Fresh[I] - W.Fresh[I]) < 0.003 && std::fabs(U.Grime[I] - W.Grime[I]) < 0.003;
			SIMTEST_CHECK(Same, "saved and sent as twelve bytes, it comes back the same");
			Degrease(W);
			SIMTEST_CHECK(!W.Any(), "the degreaser cleans her all over");
		}
	}
	return SimTest::Finish("oil_leak_test");
}

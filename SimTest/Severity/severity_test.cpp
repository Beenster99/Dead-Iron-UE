// Recce and job classes (Source/DeadIron/Sim/Severity): a truck's class of job worked out from the fault
// model and her parts gone, classes dealt from a seed (the same seed, the same jobs), and the scout's
// reports (they lock once she is moved). Run from the repository root (ctest does). Docs/Severity.md.
#include <algorithm>
#include <cstdio>
#include <memory>
#include <random>
#include <set>
#include <string>

#include "Fix/Faults.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Severity/Severity.h"
#include "Vehicle/Truck.h"
#include "Workshop/PartsRegister.h"
#include "simtest.h"

using namespace DeadIronSim;
using namespace DeadIronFix;
using namespace DeadIronSeverity;

namespace
{
struct Flat : ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0.05; }
	int Surface(double, double) const override { return SurfaceHard; }
};

struct Kind
{
	VehicleSpec Spec;
	SimWorld World;
	FixSpec Fix;
	DeadIronWorkshop::Register Reg;
	std::unique_ptr<TruckSim> Sim;
	bool Load(const std::string& K)
	{
		std::string E;
		const std::string Path = "Data/Sim/Vehicles/" + K + ".json";
		if (!VehicleSpec::LoadFile(Path, Spec, &E) || !SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E) ||
			!FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E) || !Reg.LoadFile("Data/Vehicles/" + K + "/vehicle.json", &E))
		{
			std::printf("  can't load %s: %s\n", K.c_str(), E.c_str());
			return false;
		}
		Sim = std::make_unique<TruckSim>(Spec, World);
		return true;
	}
};

struct Wreck
{
	TruckState T;
	FixState F;
	Subject Of(Kind& K) { return {&T, &F, &K.Fix, &K.Reg}; }
};

Flat Ground;

Wreck Fresh(Kind& K, double X = 0, double Z = 0)
{
	Wreck W;
	W.T = K.Sim->NewTruck("truck", X, Z, 0, Ground);
	return W;
}
} // namespace

int main()
{
	Tuning Tu;
	{
		std::string E;
		if (!SIMTEST_CHECK(Tu.LoadFile("Data/Severity/severity.json", &E), "Data/Severity/severity.json loads")) std::printf("  %s\n", E.c_str());
	}
	Kind Ranger, Scout;
	if (!SIMTEST_CHECK(Ranger.Load("ranger") && Scout.Load("scout"), "the Ranger's and the Scout's numbers load")) return SimTest::Finish("severity_test");

	SIMTEST_SECTION("The four classes");
	{
		SIMTEST_CHECK(Tu.Classes.size() == 4, "four classes");
		SIMTEST_CHECK(ClassOf(Tu, 1) && ClassOf(Tu, 1)->Name == "Quick fixes", "class 1 is quick fixes");
		SIMTEST_CHECK(ClassOf(Tu, 4) && ClassOf(Tu, 4)->Name == "Low loader or tow", "class 4 is a low loader or tow");
		SIMTEST_CHECK(!ClassOf(Tu, 0) && !ClassOf(Tu, 5), "no class 0 or 5");
		for (int c = 1; c <= 4; c++) SIMTEST_CHECK(!ClassOf(Tu, c)->Bring.empty(), "each class says what to bring");
		SIMTEST_NEAR(Tu.LockFrom, 25, 1e-9, "a report locks 25 m from where she was found");
	}

	SIMTEST_SECTION("What she is, from what is wrong with her");
	{
		Wreck W = Fresh(Ranger);
		SIMTEST_CHECK(SeverityOf(W.Of(Ranger), Tu) == 0, "a sound truck is no job");
		FaultById("flatBatteries")->Deal(W.T, W.F, Ranger.Fix, [] { return 0.5; });
		SIMTEST_CHECK(SeverityOf(W.Of(Ranger), Tu) == 1, "flat batteries: quick fixes");
		FaultById("radiatorLeak")->Deal(W.T, W.F, Ranger.Fix, [] { return 0.5; });
		SIMTEST_CHECK(SeverityOf(W.Of(Ranger), Tu) == 2, "and a leaking radiator: carried parts (the worst counts)");
		FaultById("seizedEngine")->Deal(W.T, W.F, Ranger.Fix, [] { return 0.5; });
		SIMTEST_CHECK(SeverityOf(W.Of(Ranger), Tu) == 3, "and a seized engine: a crane job");
		FaultById("strippedGearbox")->Deal(W.T, W.F, Ranger.Fix, [] { return 0.5; });
		SIMTEST_CHECK(SeverityOf(W.Of(Ranger), Tu) == 4, "and a stripped gearbox: a low loader or tow");
		// Put right, she goes down again.
		W.T.SetFault("gearbox", "stripped", 0);
		W.T.SetFault("engine", "seized", 0);
		SIMTEST_CHECK(SeverityOf(W.Of(Ranger), Tu) == 2, "gearbox and engine put right: carried parts again");
	}

	SIMTEST_SECTION("Parts missing from her");
	{
		Wreck W = Fresh(Ranger);
		W.T.Gone.push_back("starter");
		SIMTEST_CHECK(SeverityOf(W.Of(Ranger), Tu) == 2, "her starter gone: carried parts");
		W.T.Gone.push_back("wheel2");
		SIMTEST_CHECK(SeverityOf(W.Of(Ranger), Tu) == 2, "and a wheel: still carried parts (95 kg, two hands)");
		W.T.Gone.push_back("engine");
		SIMTEST_CHECK(SeverityOf(W.Of(Ranger), Tu) == 3, "her engine gone: a crane job");
		Wreck D = Fresh(Ranger);
		D.T.Gone = {"doorL", "bonnetTop", "mirrorR"};
		SIMTEST_CHECK(SeverityOf(D.Of(Ranger), Tu) == 0, "body panels off are no job (not catalogue slots)");
		Wreck G = Fresh(Ranger);
		G.T.Gone = {"gearbox"};
		SIMTEST_CHECK(SeverityOf(G.Of(Ranger), Tu) == 3, "the Ranger's 160 kg gearbox gone: a crane job");
		Wreck S = Fresh(Scout);
		S.T.Gone = {"gearbox"};
		const DeadIronWorkshop::Place* P = Scout.Reg.Find("gearbox");
		if (P) SIMTEST_CHECK(SeverityOf(S.Of(Scout), Tu) == (P->Mass > Tu.HandMost ? 3 : 2), "the Scout's gearbox weighed from her register");
		else SIMTEST_CHECK(SeverityOf(S.Of(Scout), Tu) == 2, "the Scout's gearbox (no place in her register): carried parts");
	}

	SIMTEST_SECTION("The random stream");
	{
		auto A = Stream(1234), B = Stream(1234), C = Stream(99);
		bool bSame = true, bInside = true, bDiffer = false;
		for (int i = 0; i < 200; i++)
		{
			const double a = A(), b = B(), c = C();
			bSame = bSame && a == b;
			bInside = bInside && a >= 0 && a < 1;
			bDiffer = bDiffer || a != c;
		}
		SIMTEST_CHECK(bSame, "the same seed, the same stream");
		SIMTEST_CHECK(bInside, "every number in [0, 1)");
		SIMTEST_CHECK(bDiffer, "another seed, another stream");
		// Dead Iron's own first numbers (Park and Miller, 16807): seed 0 starts at 1.
		auto Z = Stream(0);
		SIMTEST_NEAR(Z(), (16807.0 - 1) / 2147483646.0, 1e-15, "seed 0's first number is Dead Iron's");
	}

	SIMTEST_SECTION("Classes dealt to an estate");
	{
		const std::vector<int> Four = EstateClasses(4242, 4, Tu);
		SIMTEST_CHECK(std::set<int>(Four.begin(), Four.end()) == std::set<int>({1, 2, 3, 4}), "four trucks: all four classes, each once");
		SIMTEST_CHECK(EstateClasses(4242, 4, Tu) == Four, "the same seed deals the same");
		bool bOther = false;
		for (int s = 1; s < 40 && !bOther; s++) bOther = EstateClasses(s, 4, Tu) != Four;
		SIMTEST_CHECK(bOther, "other seeds deal other orders");
		const std::vector<int> Three = EstateClasses(77, 3, Tu);
		SIMTEST_CHECK(std::set<int>(Three.begin(), Three.end()).size() == 3, "three trucks: three different classes");
		const std::vector<int> Six = EstateClasses(77, 6, Tu);
		SIMTEST_CHECK(Six[4] == Six[0] && Six[5] == Six[1], "more trucks than classes: they go round again");
		Tuning None = Tu;
		None.Estate.clear();
		const std::vector<int> Z = EstateClasses(77, 3, None);
		SIMTEST_CHECK(Z == std::vector<int>({0, 0, 0}), "no classes to deal: none dealt");
	}

	SIMTEST_SECTION("A class dealt onto a truck");
	{
		for (int c = 1; c <= 4; c++)
		{
			Wreck W = Fresh(Ranger, 10.0 * c, -3.0 * c);
			const Found At = DealClass(W.Of(Ranger), c, 1000 + c, Tu);
			char Line[96];
			std::snprintf(Line, sizeof Line, "a sound Ranger dealt class %d is class %d", c, c);
			SIMTEST_CHECK(At.bSet && At.Cls == c && SeverityOf(W.Of(Ranger), Tu) == c, Line);
			SIMTEST_CHECK(At.X == W.T.Pos.x && At.Z == W.T.Pos.z, "where she was found is where she lies");
			SIMTEST_CHECK(!FaultsOf(W.T, W.F, Ranger.Fix).empty(), "she has a fault to find");
		}
		// The same seed, the same fault.
		Wreck A = Fresh(Ranger), B = Fresh(Ranger);
		DealClass(A.Of(Ranger), 2, 555, Tu);
		DealClass(B.Of(Ranger), 2, 555, Tu);
		SIMTEST_CHECK(FaultsOf(A.T, A.F, Ranger.Fix) == FaultsOf(B.T, B.F, Ranger.Fix), "the same seed deals the same fault");
		// Worse already: nothing more dealt.
		Wreck W = Fresh(Ranger);
		FaultById("seizedEngine")->Deal(W.T, W.F, Ranger.Fix, [] { return 0.5; });
		const size_t Had = FaultsOf(W.T, W.F, Ranger.Fix).size();
		const Found At = DealClass(W.Of(Ranger), 1, 9, Tu);
		SIMTEST_CHECK(At.Cls == 3 && FaultsOf(W.T, W.F, Ranger.Fix).size() == Had, "a crane job asked to be class 1 stays as she is");
		// Class 0: as she is.
		Wreck O = Fresh(Ranger);
		SIMTEST_CHECK(DealClass(O.Of(Ranger), 0, 9, Tu).Cls == 0 && FaultsOf(O.T, O.F, Ranger.Fix).empty(), "class 0 deals nothing");
		// Only faults her kind has and the sim models: many seeds on the Scout (a diesel: no petrol ignition).
		bool bAllHers = true;
		for (int s = 0; s < 60; s++)
		{
			Wreck X = Fresh(Scout);
			DealClass(X.Of(Scout), 1 + s % 2, s * 7 + 1, Tu);
			for (const std::string& Id : FaultsOf(X.T, X.F, Scout.Fix))
			{
				const FaultDef* F = FaultById(Id);
				bAllHers = bAllHers && F && F->bModelled && F->bEstate && FaultApplies(*F, Scout.Spec);
			}
		}
		SIMTEST_CHECK(bAllHers, "only faults her kind can have, modelled and dealt to wrecks");
	}

	SIMTEST_SECTION("An estate's trucks made jobs");
	{
		Wreck W[4] = {Fresh(Ranger, 120, -40), Fresh(Ranger, -300, 210), Fresh(Ranger, 55, 900), Fresh(Ranger, 2836.9, -2094.9)};
		std::vector<Subject> Of;
		for (Wreck& X : W) Of.push_back(X.Of(Ranger));
		const std::vector<Found> Jobs = DealJobs(Of, Tu);
		std::set<int> Cls;
		for (const Found& F : Jobs) Cls.insert(F.Cls);
		SIMTEST_CHECK(Jobs.size() == 4 && Cls == std::set<int>({1, 2, 3, 4}), "four trucks in trouble: one of each class");
		Wreck V[4] = {Fresh(Ranger, 120, -40), Fresh(Ranger, -300, 210), Fresh(Ranger, 55, 900), Fresh(Ranger, 2836.9, -2094.9)};
		std::vector<Subject> Of2;
		for (Wreck& X : V) Of2.push_back(X.Of(Ranger));
		const std::vector<Found> Again = DealJobs(Of2, Tu);
		bool bSame = true;
		for (size_t i = 0; i < 4; i++) bSame = bSame && Again[i].Cls == Jobs[i].Cls && FaultsOf(V[i].T, V[i].F, Ranger.Fix) == FaultsOf(W[i].T, W[i].F, Ranger.Fix);
		SIMTEST_CHECK(bSame, "the same trucks in the same places: the same jobs (host and a reload agree)");
	}

	SIMTEST_SECTION("The scout's report");
	{
		Wreck W = Fresh(Ranger, 100, 100);
		Reports R;
		std::string Why;
		Found None;
		SIMTEST_CHECK(!R.Report("w", W.T, None, 2, "Ali", Tu, &Why) && !Why.empty(), "no report on a truck nobody has found");
		const Found At = DealClass(W.Of(Ranger), 2, 31, Tu);
		SIMTEST_CHECK(ReportOpen(W.T, At, Tu), "found where she lies: a report may be made");
		SIMTEST_CHECK(R.Report("w", W.T, At, 3, "Ali", Tu) && R.Of("w") == 3 && R.LineOf("w")->By == "Ali", "Ali reports a crane job");
		SIMTEST_CHECK(!R.Good("w", At), "a wrong report is not a good one");
		SIMTEST_CHECK(R.Report("w", W.T, At, 2, "Sam", Tu) && R.Of("w") == 2 && R.Good("w", At), "Sam changes it to carried parts: right");
		SIMTEST_CHECK(!R.Report("w", W.T, At, 5, "Sam", Tu) && R.Of("w") == 2, "no class 5");
		SIMTEST_CHECK(R.Report("w", W.T, At, 0, "Sam", Tu) && R.Of("w") == 0 && !R.LineOf("w"), "0 takes the report back");
		R.Report("w", W.T, At, 2, "Sam", Tu);
		W.T.Pos.x += 20;
		SIMTEST_CHECK(ReportOpen(W.T, At, Tu), "moved 20 m: still open");
		W.T.Pos.z += 20;
		SIMTEST_CHECK(!ReportOpen(W.T, At, Tu), "moved 28 m: the report stands");
		SIMTEST_CHECK(!R.Report("w", W.T, At, 1, "Ali", Tu, &Why) && R.Of("w") == 2, "and can't be changed");
		SIMTEST_CHECK(R.Good("w", At), "it is still a good report");
		// Mended, she is no job, but what she was when found is what is paid.
		W.T.SetFault("radiator", "leak", 0);
		SIMTEST_CHECK(R.Good("w", At), "mended: the report is judged on how she was found");
		R.Forget("w");
		SIMTEST_CHECK(R.All().empty(), "forgotten");
	}

	return SimTest::Finish("severity_test");
}

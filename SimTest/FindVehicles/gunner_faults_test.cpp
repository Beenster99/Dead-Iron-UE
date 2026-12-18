// The Morvern Gunner's own faults (Docs/NewVehicles.md N2b), dealt by name on the real Gunner sim: each is a
// quantity on a part, and what the player meets at the wheel follows from the sim, not from a script.
//   deadTankPump      cranks and never fires; no fuel reaches her
//   splitDiaphragm    starts and idles, but pulls less (the piston stays down revved)
//   wornCamFollowers  starts, but pulls less (every valve lifts short)
//   blowingManifold   starts and runs; ManifoldBlow says so for her sound
//   stuckDiffLock     the switch off, her rear wheels still turn together round a tight turn
#include "simtest.h"
#include "Fix/Faults.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Vehicle/EngineParts.h"
#include "Vehicle/RunningGear.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace DeadIronSim;
using namespace DeadIronFix;

#define CHECKS(Cond, What) SIMTEST_CHECK(Cond, std::string(What).c_str())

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
	std::mt19937 Rng{101};

	bool Load()
	{
		std::string E;
		const std::string Path = "Data/Sim/Vehicles/gunner.json";
		if (!VehicleSpec::LoadFile(Path, Spec, &E) || !SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E) ||
			!FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E))
		{
			std::printf("  can't load the Gunner: %s\n", E.c_str());
			return false;
		}
		Sim = std::make_unique<TruckSim>(Spec, World);
		return true;
	}
	Random Rand()
	{
		return [this]() { return std::uniform_real_distribution<double>(0, 1)(Rng); };
	}
	void New(const std::vector<std::string>& Faults)
	{
		T = Sim->NewTruck("gunner", 0, 0, 0, Ground);
		DealCondition(T, F, Fix, "healthy", Rand());
		for (const std::string& G : Faults)
			if (const FaultDef* D = FaultById(G)) D->Deal(T, F, Fix, Rand());
		Run(2);
	}
	void Run(double Seconds)
	{
		const int Ticks = int(Seconds * 60 + 0.5);
		for (int k = 0; k < Ticks; k++)
		{
			for (int s = 0; s < 4; s++) Sim->Step(T, 1.0 / 240, Ground);
			StepFix(Fix, T, F);
		}
	}
	// Cranks up to 8 s; then whether she is still running 20 s later.
	bool StartsAndRuns()
	{
		T.Master = true;
		T.Stop = false;
		T.Gear = 0;
		T.Starter = true;
		for (int k = 0; k < 8 * 60 && !T.Engine.Running; k++) Run(1.0 / 60);
		T.Starter = false;
		Run(20);
		return T.Engine.Running;
	}
	// Started, then off the handbrake, full throttle 10 s in second (Gear 3), then 30 s in fourth (Gear 5),
	// where her top revs are what count: how far (m).
	double Pull()
	{
		if (!StartsAndRuns()) return 0;
		const V3 From = T.Pos;
		T.Handbrake = false;
		T.Gear = 3;
		T.Throttle = 1;
		Run(10);
		T.Gear = 5;
		Run(30);
		T.Throttle = 0;
		return (T.Pos - From).Length();
	}
	// Started, then round on full lock in first, the diff lock switch off, 10 s: how far apart her two rear
	// wheels' spins are, on average (rad/s): an open diff lets the outer one run faster.
	double RearSplit()
	{
		if (!StartsAndRuns()) return -1;
		T.DiffLock = false;
		T.Handbrake = false;
		T.Gear = 1;
		T.Throttle = 0.35;
		T.Steer = Spec.Steering.MaxDeg * 3.14159265 / 180;
		Run(4);
		double Sum = 0;
		int N = 0;
		for (int k = 0; k < 6 * 10; k++)
		{
			Run(0.1);
			Sum += std::fabs(T.Wheels[2].Omega - T.Wheels[3].Omega);
			N++;
		}
		T.Throttle = 0;
		return Sum / std::max(1, N);
	}
};
} // namespace

int main()
{
	Rig G;
	if (!G.Load())
	{
		CHECKS(false, "the Gunner's sim loads");
		return SimTest::Finish("gunner_faults_test");
	}

	SIMTEST_SECTION("Its own faults are in the fault list, modelled, and dealt only by name");
	for (const char* Id : {"deadTankPump", "splitDiaphragm", "wornCamFollowers", "blowingManifold", "stuckDiffLock"})
	{
		const FaultDef* D = FaultById(Id);
		CHECKS(D && D->bModelled && !D->bEstate, std::string(Id) + ": modelled, never dealt on the estate");
		G.New({Id});
		const std::vector<std::string> Now = FaultsOf(G.T, G.F, G.Fix);
		std::string Got;
		for (const std::string& N : Now) Got += " " + N;
		CHECKS(Now.size() == 1 && Now[0] == Id, std::string(Id) + ": dealt alone, it is the only fault it has (" + Got + " )");
	}

	SIMTEST_SECTION("What each does at the wheel");
	G.New({});
	CHECKS(G.StartsAndRuns(), "a sound Gunner starts and runs");
	G.New({});
	const double Far = G.Pull();
	std::printf("  revs at the end of a sound pull %.0f\n", G.T.Engine.Rpm);
	G.New({"deadTankPump"});
	CHECKS(!G.StartsAndRuns(), "deadTankPump: it cranks and never fires");
	CHECKS(G.T.Systems.Primed < G.Spec.FuelSystem.FireAt, "deadTankPump: no fuel reaches it");
	CHECKS(FuelToFilter(G.Spec, G.T) == 0, "deadTankPump: nothing at a cracked pipe");
	G.New({"splitDiaphragm"});
	const double Diaphragm = G.Pull();
	G.New({"wornCamFollowers"});
	const double Followers = G.Pull();
	G.New({"blowingManifold"});
	const bool ManifoldRuns = G.StartsAndRuns();
	const double Blow = ManifoldBlow(G.T);
	std::printf("  a 40 s pull, second then fourth: sound %.1f m, split diaphragm %.1f m, worn followers %.1f m\n", Far, Diaphragm, Followers);
	CHECKS(Diaphragm > 0 && Diaphragm < Far * 0.9, "splitDiaphragm: it starts, but pulls less");
	CHECKS(Followers > 0 && Followers < Far * 0.9, "wornCamFollowers: it starts, but pulls less");
	CHECKS(ManifoldRuns && Blow > 0.3, "blowingManifold: it runs, and its manifold blows (for its sound)");

	G.New({});
	const double Open = G.RearSplit();
	G.New({"stuckDiffLock"});
	CHECKS(RunningGear::DiffLockIn(G.T) && !G.T.DiffLock, "stuckDiffLock: locked, though the switch is off");
	const double Stuck = G.RearSplit();
	std::printf("  round on full lock, rear wheels' spin apart: sound %.3f rad/s, diff lock stuck %.3f rad/s\n", Open, Stuck);
	CHECKS(Open > 0.05 && Stuck >= 0 && Stuck < Open * 0.3, "stuckDiffLock: its rear wheels turn together round a tight turn");
	return SimTest::Finish("gunner_faults_test");
}

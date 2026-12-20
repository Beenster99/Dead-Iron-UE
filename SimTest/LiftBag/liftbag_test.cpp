// The lifting bag (Source/DeadIron/Sim/Recovery/LiftBag): every truck, lying on her side on firm flat ground, is stood
// back up by the bag laid where the hands lay it (BagSpot), blown up by her own exhaust at a fast tick-over; the lighter
// trucks by the foot pump too. With nothing on its hose the bag lets down. (The person, 16 Dec 2026: the bag is now the
// only way to right a truck; the Backspace auto-right is gone.)
//
//   cmake -S SimTest -B build/simtest && cmake --build build/simtest --config Release
//   ctest --test-dir build/simtest -C Release --output-on-failure -R liftbag
//   (or build/simtest/LiftBag/liftbag_test [kind] -v   for one kind, its rise every half second)
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "simtest.h"
#include "Recovery/LiftBag.h"
#include "Recovery/Recovery.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"

using namespace DeadIronSim;

namespace
{
struct FlatGround : ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0.1; }
	int Surface(double, double) const override { return 0; }
};

// Her shape's height (m from the ground, standing): the game hands the bag her whole shape's bounds (her cab and roof),
// the sim's own body points are only where she rubs the ground. Roughly each truck's roof.
double RoofOf(const std::string& Kind)
{
	static const std::map<std::string, double> Roof = {{"scout", 2.0}, {"gunner", 2.9}, {"wayfarer", 2.1}, {"ranger", 2.9}, {"carrier", 3.0},
		{"surveyor", 3.0}, {"sixty", 2.6}, {"drover", 3.3}, {"colossus", 3.4}};
	const auto It = Roof.find(Kind);
	return It != Roof.end() ? It->second : 2.8;
}

// A truck that can stand up again with the foot pump alone (the rest need an engine: their own or one beside them).
bool PumpRights(const VehicleSpec& Spec) { return Spec.Mass < 9600; }

struct Rise
{
	bool Up = false;
	double Seconds = 0, Best = -1;
};

// On her side, settled; then the bag laid at BagSpot and fed until she is up (or Most seconds go by).
Rise RightHer(const LiftBagTuning& T, const TruckSim& Sim, const BagBody& Box, bool bPump, double Most, bool bVerbose)
{
	FlatGround G;
	TruckState S = Sim.NewTruck("t", 0, 0, 0, G);
	SetUpJob(S, Sim, EJob::OverTheEdge);
	const double Dt = 1.0 / 60;
	for (int i = 0; i < 180 * 4; i++) Sim.Step(S, Dt / 4, G);
	Rise R;
	LiftBag B;
	if (!BagSpot(T, Box, Sim, S, 5, 5, B.X, B.Z, B.Yaw)) return R;
	B.Feed = bPump ? EBagFeed::Pump : EBagFeed::Exhaust;
	const std::vector<BagTruck> Trucks{{&S, &Sim, Box}};
	for (int i = 0; i < int(Most * 60); i++)
	{
		const double P = BagPressure(T, B.Gas, B.Lift);
		double In = 0;
		if (bPump) In = PumpFlow(T, P);
		else
		{
			// (Her engine at a fast tick-over: the player holds the hand throttle up while the bag fills.)
			TruckState E = S;
			E.Engine.Running = true;
			E.Engine.Rpm = 1800;
			In = ExhaustFlow(T, E, P);
		}
		StepBag(T, B, Dt, In, G, Trucks);
		for (int k = 0; k < 4; k++)
		{
			S.Pulls.clear();
			BagPush(T, B, Box, Sim, S, S.Pulls);
			Sim.Step(S, Dt / 4, G);
		}
		R.Seconds += Dt;
		R.Best = std::max(R.Best, Upright(S));
		if (bVerbose && i % 30 == 0) std::printf("      %5.1f s  upright %.2f  bag %.2f m high, %.2f m3, pushing %.0f kN\n", R.Seconds, Upright(S), B.Lift, B.Gas, B.Load / 1000);
		if (Upright(S) > 0.9)
		{
			R.Up = true;
			break;
		}
	}
	return R;
}

// (19 Dec 2026, the person: the bag must lay under a truck on her wheels too.) Standing, settled; the bag laid under
// her where a player at (Fx, Fz) lays it (BagSpotUnder), fed for Most seconds. Her chassis's height over the bag then,
// and the least upright she was.
struct Lifted
{
	bool Laid = false, Under = false;
	double Before = 0, After = 0, Least = 1;
};
Lifted LiftUnder(const LiftBagTuning& T, const TruckSim& Sim, const BagBody& Box, double Fx, double Fz, bool bPump, double Most)
{
	FlatGround G;
	TruckState S = Sim.NewTruck("t", 0, 0, 0, G);
	const double Dt = 1.0 / 60;
	for (int i = 0; i < 180 * 4; i++) Sim.Step(S, Dt / 4, G);
	Lifted L;
	LiftBag B;
	L.Laid = BagSpotUnder(T, Box, Sim, S, Fx, Fz, B.X, B.Z, B.Yaw);
	if (!L.Laid) return L;
	B.Under = true;
	B.Feed = bPump ? EBagFeed::Pump : EBagFeed::Exhaust;
	auto Height = [&]() {
		double H = -1;
		BodyAbove(BoxFor(Box, B), Sim, S, B.X, B.Z, 0, H);
		return H;
	};
	L.Before = Height();
	const std::vector<BagTruck> Trucks{{&S, &Sim, Box}};
	for (int i = 0; i < int(Most * 60); i++)
	{
		const double P = BagPressure(T, B.Gas, B.Lift);
		double In = 0;
		if (bPump) In = PumpFlow(T, P);
		else
		{
			TruckState E = S;
			E.Engine.Running = true;
			E.Engine.Rpm = 1800;
			In = ExhaustFlow(T, E, P);
		}
		StepBag(T, B, Dt, In, G, Trucks);
		for (int k = 0; k < 4; k++)
		{
			S.Pulls.clear();
			BagPush(T, B, Box, Sim, S, S.Pulls);
			Sim.Step(S, Dt / 4, G);
		}
		L.Least = std::min(L.Least, Upright(S));
		if (getenv("BAGV") && i % 30 == 0) std::printf("      %5.1f s up %.2f bag %.2f m gas %.2f push %.0f kN chassis %.2f vy %.2f\n", i / 60.0, Upright(S), B.Lift, B.Gas, B.Load / 1000, Height(), S.Vel.y);
	}
	L.After = Height();
	return L;
}

void Shape(const LiftBagTuning& T)
{
	SIMTEST_SECTION("The bag's shape and its gas");
	const BagSectionOf Round = BagSection(T, T.Diameter), Flat = BagSection(T, T.Flat);
	SIMTEST_NEAR(Round.Area, Pi * T.Diameter * T.Diameter / 4, 1e-9, "blown round, its section is a circle the bag's diameter across");
	SIMTEST_NEAR(Round.Flat, 0, 1e-9, "and has no flat to press with");
	SIMTEST_CHECK(Flat.Flat > 2.5 && Flat.Area < 0.1, "laid flat it is a wide flat strip with almost nothing in it");
	const double V = T.Length * Round.Area;
	SIMTEST_NEAR(BagPressure(T, V, T.Diameter), 0, 1e-6, "a round bag holding its own volume of air is at the air's pressure");
	SIMTEST_NEAR(BagPressure(T, 1.5 * V, T.Diameter), 101325 * 0.5, 1e-6, "half as much again is half an atmosphere over");
	// Nothing over it: fed, it rises round; the relief valve holds it at Relief.
	FlatGround G;
	LiftBag B;
	B.Feed = EBagFeed::Pump;
	for (int i = 0; i < 60 * 300; i++) StepBag(T, B, 1.0 / 60, PumpFlow(T, BagPressure(T, B.Gas, B.Lift)), G, {});
	SIMTEST_NEAR(B.Lift, T.Diameter, 1e-6, "pumped with nothing on it, it blows up round");
	SIMTEST_CHECK(BagPressure(T, B.Gas, B.Lift) <= T.PumpMost + 1 && B.Load == 0, "no harder than the foot pump can push, and pushing on nothing");
	SIMTEST_CHECK(PumpFlow(T, T.PumpMost) == 0 && PumpFlow(T, 0) == T.PumpRate, "the foot pump puts in its rate at nothing, none at its most");
	TruckState Off;
	SIMTEST_CHECK(ExhaustFlow(T, Off, 0) == 0, "an engine that isn't running blows nothing in");
	// The hose off: it lets down.
	B.Feed = EBagFeed::None;
	const double Was = B.Gas;
	for (int i = 0; i < 60 * 10; i++) StepBag(T, B, 1.0 / 60, 0, G, {});
	SIMTEST_CHECK(B.Gas < Was * 0.1 && B.Lift < T.Diameter * 0.6, "with nothing on its hose it lets down in ten seconds");
}

void Trucks(const LiftBagTuning& T, const std::string& Only, bool bVerbose)
{
	std::string Err;
	SimWorld World;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), ("the world's numbers load " + Err).c_str());
	int Kinds = 0;
	for (const std::string& Kind : SimTest::KindsOf({"truck"}))
	{
		if (!Only.empty() && Kind != Only) continue;
		const std::string Path = "Data/Sim/Vehicles/" + Kind + ".json";
		if (SimTest::KindStage(Kind) != "in game" || !std::ifstream(Path)) continue;
		SIMTEST_SECTION(("The lifting bag stands the " + Kind + " up").c_str());
		VehicleSpec Spec;
		SIMTEST_CHECK(VehicleSpec::LoadFile(Path, Spec, &Err), ("its numbers load " + Err).c_str());
		const TruckSim Sim(Spec, World);
		BagBody Box = BodyBoxOf(Sim);
		Box.Hi.y = std::max(Box.Hi.y, RoofOf(Kind));
		Kinds++;
		const Rise E = RightHer(T, Sim, Box, false, 120, bVerbose);
		std::printf("    her own exhaust: %s in %.0f s (most upright %.2f)\n", E.Up ? "up" : "NOT up", E.Seconds, E.Best);
		SIMTEST_CHECK(E.Up, "on her side, the bag on her own exhaust stands her up inside two minutes");
		const Rise P = RightHer(T, Sim, Box, true, 150, bVerbose);
		std::printf("    the foot pump: %s in %.0f s (most upright %.2f)\n", P.Up ? "up" : "not up", P.Seconds, P.Best);
		if (PumpRights(Spec)) SIMTEST_CHECK(P.Up, "a truck under 9.6 t: the foot pump stands her up too, inside two and a half minutes");
		else SIMTEST_CHECK(P.Best > 0.05, "a heavier truck: the foot pump lifts her, but an engine has to stand her up");
		// On her wheels: laid under her tail (the player behind her) and under her left side, on her exhaust.
		{
			FlatGround G;
			const TruckState Stood = Sim.NewTruck("t", 0, 0, 0, G);
			double Lx = 0, Lz = 0, Ly = 0;
			SIMTEST_CHECK(!BagSpot(T, Box, Sim, Stood, 5, 5, Lx, Lz, Ly), "on her wheels the lying-over spot doesn't fit her");
			const Lifted Tail = LiftUnder(T, Sim, Box, 0, 12, false, 60);
			std::printf("    under her tail: chassis %.2f m -> %.2f m up, least upright %.2f\n", Tail.Before, Tail.After, Tail.Least);
			SIMTEST_CHECK(Tail.Laid, "standing, the bag lays under her");
			SIMTEST_CHECK(Tail.After > Tail.Before + 0.25, "under her tail on her exhaust it lifts her tail a quarter metre or more inside a minute");
			SIMTEST_CHECK(Tail.After < T.UnderMost + 0.15, "but no higher than the bag lifts under a truck");
			SIMTEST_CHECK(Tail.Least > 0.8, "and she stays on her wheels");
			const Lifted Side = LiftUnder(T, Sim, Box, -8, 0, !PumpRights(Spec) ? false : true, 90);
			std::printf("    under her left side (%s): chassis %.2f m -> %.2f m up, least upright %.2f\n", PumpRights(Spec) ? "foot pump" : "exhaust", Side.Before, Side.After, Side.Least);
			SIMTEST_CHECK(Side.After > Side.Before + 0.15, "under her side it lifts that side");
			SIMTEST_CHECK(Side.Least > 0.8, "and doesn't tip her over");
		}
	}
	SIMTEST_CHECK(Kinds >= 1, "trucks tried");
}
} // namespace

int main(int argc, char** argv)
{
	std::string Only;
	bool bVerbose = false;
	for (int i = 1; i < argc; i++)
	{
		if (!std::strcmp(argv[i], "-v")) bVerbose = true;
		else Only = argv[i];
	}
	std::string Err;
	LiftBagTuning T;
	SIMTEST_CHECK(LiftBagTuning::LoadFile("Data/Sim/Recovery/liftbag.json", T, &Err), ("the bag's numbers load " + Err).c_str());
	if (Only.empty()) Shape(T);
	Trucks(T, Only, bVerbose);
	return SimTest::Finish("liftbag_test");
}

// Coasting on the estate's roads (0.17.0 playtest, the person: "it feels like the friction might be too strong on the
// ground - now we have the delay in the gear change the carrier grinds to a halt in that delay and i am on a road and
// barely any incline"). The roads' and tracks' packed soil (EstateGround::WaySoil, 0.2 dry) dragged a rolling truck
// back at 1.1 to 1.4 m/s2, like loose sand: the mud's drag and churn now come in with the ground's give
// (MudContact::Give). Every wheeled kind, on dry road soil:
//   - rolling free out of gear she loses under 0.6 m/s each second (a dirt road's rolling, about 0.04 g);
//   - through an automatic change up from first, foot down, she loses under 2 km/h in its pause;
// and in mud (0.6) she still slows hard rolling free.
//
//   build/simtest/Coast/coast_test [-v]
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "simtest.h"
#include "Vehicle/Truck.h"

using namespace DeadIronSim;

namespace
{
const char* const Kinds[] = {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus", "gunner", "sixty"};
// A dry estate road's soil (EstateGround::WaySoil: 0.2, 0.1 to 0.34 along it) and the mud of a field in the wet.
constexpr double Road = 0.2, RoadSoft = 0.3, Mud = 0.6;

struct Flat : ITerrain
{
	double Soft = Road;
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return Soft; }
	int Surface(double, double) const override { return SurfaceGravel; }
};

// Started, then foot down through first for Accel s; Then(t, s) each tick after (s from then) until Secs.
template <typename F>
TruckState Drive(const TruckSim& Sim, Flat& G, double Accel, int Gear, double Secs, F&& Then)
{
	TruckState t = Sim.NewTruck("t", 0, 0, 0, G);
	const int Start = 300, Go = Start + int(Accel * 60);
	for (int i = 0; i < Go + int(Secs * 60); i++)
	{
		t.Master = true;
		t.Starter = !t.Engine.Running && i < 240;
		if (i > Start)
		{
			t.Handbrake = false;
			t.Range = 1;
			t.Throttle = 1;
			t.Gear = Gear;
		}
		if (i >= Go) Then(t, (i - Go) / 60.0);
		for (int k = 0; k < 4; k++) Sim.Step(t, 1.0 / 240, G);
	}
	return t;
}
} // namespace

int main(int argc, char** argv)
{
	const bool Verbose = argc > 1 && !std::strcmp(argv[1], "-v");
	std::string Err;
	SimWorld World;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), ("the world's numbers load " + Err).c_str());
	for (const char* K : Kinds)
	{
		SIMTEST_SECTION((std::string("Coasting: ") + K).c_str());
		VehicleSpec Spec;
		if (!SIMTEST_CHECK(VehicleSpec::LoadFile(std::string("Data/Sim/Vehicles/") + K + ".json", Spec, &Err), ("loads " + Err).c_str())) continue;
		if (Spec.Tracked || Spec.Trailer) continue;
		TruckSim Sim(Spec, World);
		const std::string P = std::string(K) + ": ";

		// Rolling free: up to speed in second, then out of gear, foot off, for two seconds.
		auto Coast = [&](double Soft, double& From, double& To) {
			Flat G;
			G.Soft = Soft;
			From = -1;
			TruckState t = Drive(Sim, G, 8, 2, 2, [&](TruckState& T, double) {
				if (From < 0) From = std::fabs(T.Speed);
				T.Gear = 0;
				T.Throttle = 0;
			});
			To = std::fabs(t.Speed);
			return (From - To) / 2;
		};
		double From = 0, To = 0;
		const double OnRoad = Coast(Road, From, To);
		if (Verbose) std::printf("  dry road: %.1f to %.1f km/h in 2 s rolling free, %.2f m/s2\n", From * 3.6, To * 3.6, OnRoad);
		SIMTEST_CHECK(From > 2.0, (P + "she gets going on a dry road").c_str());
		SIMTEST_CHECK(OnRoad < 0.6, (P + "rolling free on a dry road she loses under 0.6 m/s each second").c_str());
		const double OnSoftRoad = Coast(RoadSoft, From, To);
		if (Verbose) std::printf("  softest stretch: %.1f to %.1f km/h, %.2f m/s2\n", From * 3.6, To * 3.6, OnSoftRoad);
		SIMTEST_CHECK(OnSoftRoad < 1.2, (P + "on a road's softest stretch she still rolls on").c_str());
		const double InMud = Coast(Mud, From, To);
		if (Verbose) std::printf("  mud: %.1f to %.1f km/h, %.2f m/s2\n", From * 3.6, To * 3.6, InMud);
		// (In mud she may not get going in second at all: that's held back too.)
		SIMTEST_CHECK(From < 1.0 || InMud > 2 * OnRoad, (P + "mud still holds her back far more than a road").c_str());

		// Through an automatic change up from first, foot down all the while (the change lifts it for her): on a dry
		// road she keeps most of what she had, out of gear for the change's pause.
		{
			Flat G;
			double Before = -1, Least = 1e9, At = 0;
			TruckState t = Drive(Sim, G, 0, 1, 30, [&](TruckState& T, double S) {
				if (Before < 0 && T.Shift.InMesh == 1 && T.Engine.Rpm > 0.85 * Spec.Engine.MaxRpm)
				{
					Before = std::fabs(T.Speed);
					At = S;
				}
				if (Before >= 0)
				{
					T.Gear = 2;
					// (The least she does from the lever moving until the new gear has her going again.)
					if (S - At < Spec.Gearbox.ShiftTime + 0.5) Least = std::fmin(Least, std::fabs(T.Speed));
				}
			});
			if (Verbose) std::printf("  change up 1-2 on a dry road: %.1f km/h before, %.1f at the least out of gear, %.1f km/h after\n", Before * 3.6, Least * 3.6, std::fabs(t.Speed) * 3.6);
			SIMTEST_CHECK(Before > 0, (P + "she revs out in first on a dry road").c_str());
			// (Out of gear for most of her ShiftTime, at a dirt road's 0.04 g or so: a km/h or two, not her way.)
			SIMTEST_CHECK(Before - Least < 2.0 / 3.6, (P + "through the change's pause she loses under 2 km/h on a dry road").c_str());
		}
	}
	return SimTest::Finish("coast_test");
}

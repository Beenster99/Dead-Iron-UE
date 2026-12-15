// Ride (0.17.0 playtest, the person: "The larger trucks seem to have too stiff suspension, there needs to be more
// travel in the suspension - it helps to make the challenge of driving more obvious, diving on brakes and bumping on
// gear changes"). Every wheeled kind, on firm level ground:
//   - the bigger ones bounce slowly on their springs, empty (each corner's own frequency, under 1.35 Hz), and the
//     smaller ones under 1.8 Hz;
//   - braking hard, the nose dives visibly, without the springs going down onto the bump stops;
//   - a change up rocks her: she pitches through the change and the take-up (3 cm at her axles);
//   - the bigger ones, carrying 5 t over their back axles, still stand off their bump stops (their leaf packs' second stage).
//
//   build/simtest/Ride/ride_test [-v]
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "simtest.h"
#include "Vehicle/Truck.h"

using namespace DeadIronSim;

namespace
{
struct Kind
{
	const char* Id;
	bool Big;
};
const Kind Kinds[] = {{"scout", false}, {"wayfarer", false}, {"gunner", false}, {"ranger", true}, {"surveyor", true}, {"carrier", true}, {"drover", true}, {"colossus", true}};
constexpr double Pie = 3.14159265358979;

struct Flat : ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0.02; }
	int Surface(double, double) const override { return SurfaceHard; }
};

// Her nose up (+) or down (-), degrees (her nose is her -z).
double Pitch(const TruckState& t)
{
	const V3 F = V3(0, 0, -1).Rotated(t.Rot);
	return std::asin(std::fmax(-1.0, std::fmin(1.0, F.y))) * 180 / Pie;
}

void Tick(const TruckSim& Sim, TruckState& t, const Flat& G)
{
	for (int k = 0; k < 4; k++) Sim.Step(t, 1.0 / 240, G);
}

// Started and settled on her wheels (5 s), handbrake on.
TruckState Settled(const TruckSim& Sim, const Flat& G, double Cargo = 0, V3 At = {0, 1, 0})
{
	TruckState t = Sim.NewTruck("t", 0, 0, 0, G);
	t.Cargo = Cargo;
	t.CargoAt = At;
	for (int i = 0; i < 300; i++)
	{
		t.Master = true;
		t.Starter = !t.Engine.Running && i < 240;
		Tick(Sim, t, G);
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
	const Flat G;
	for (const Kind& Kd : Kinds)
	{
		const std::string K = Kd.Id;
		SIMTEST_SECTION(("Ride: " + K).c_str());
		VehicleSpec Spec;
		if (!SIMTEST_CHECK(VehicleSpec::LoadFile("Data/Sim/Vehicles/" + K + ".json", Spec, &Err), ("loads " + Err).c_str())) continue;
		TruckSim Sim(Spec, World);
		const auto& Su = Spec.Suspension;
		const std::string P = K + ": ";

		// Each corner's bounce on its spring, empty.
		TruckState t = Settled(Sim, G);
		double Fastest = 0;
		for (size_t w = 0; w < t.Wheels.size(); w++)
		{
			const double M = t.Wheels[w].Load / 9.81, Kn = Sim.Kit().Mounts[w].Stiffness;
			Fastest = std::fmax(Fastest, std::sqrt(Kn / std::fmax(1.0, M)) / (2 * Pie));
		}
		if (Verbose) std::printf("  empty: fastest corner bounces at %.2f Hz\n", Fastest);
		SIMTEST_CHECK(Fastest < (Kd.Big ? 1.35 : 1.8), (P + "empty, she bounces slowly on her springs").c_str());

		// Braking hard from speed in second: her nose goes down, her springs stay off their stops.
		{
			TruckState d = Settled(Sim, G);
			const double Rest = Pitch(d);
			double Dive = 0, Least = 1e9, From = 0;
			for (int i = 0; i < 60 * 16; i++)
			{
				const double S = i / 60.0;
				d.Handbrake = false;
				d.Range = 1;
				if (S < 12)
				{
					d.Gear = S < 4 ? 1 : 2;
					d.Throttle = 1;
				}
				else
				{
					if (From == 0) From = std::fabs(d.Speed);
					d.Gear = 0;
					d.Throttle = 0;
					d.Brake = 1;
					Dive = std::fmin(Dive, Pitch(d) - Rest);
					for (const WheelState& W : d.Wheels) Least = std::fmin(Least, W.Length);
				}
				Tick(Sim, d, G);
			}
			if (Verbose) std::printf("  braking from %.0f km/h: nose down %.2f deg, shortest spring %.3f m (stops at %.2f)\n", From * 3.6, -Dive, Least, Su.MinLength);
			SIMTEST_CHECK(-Dive > (Kd.Big ? 0.8 : 0.6), (P + "braking hard, her nose dives").c_str());
			SIMTEST_CHECK(Least > Su.MinLength, (P + "braking hard, her springs stay off their bump stops").c_str());
		}

		// A change up, foot down: she rocks through it.
		{
			TruckState d = Settled(Sim, G);
			const double Rest = Pitch(d);
			double Lo = 1e9, Hi = -1e9, At = -1;
			for (int i = 0; i < 60 * 20; i++)
			{
				const double S = i / 60.0;
				d.Handbrake = false;
				d.Range = 1;
				d.Throttle = 1;
				if (At < 0 && d.Shift.InMesh == 1 && d.Engine.Rpm > 0.85 * Spec.Engine.MaxRpm) At = S;
				d.Gear = At < 0 ? 1 : 2;
				if (At >= 0 && S - At < Spec.Gearbox.ShiftTime + 1.5)
				{
					Lo = std::fmin(Lo, Pitch(d) - Rest);
					Hi = std::fmax(Hi, Pitch(d) - Rest);
				}
				Tick(Sim, d, G);
			}
			// (How far her ends rock against each other, over her wheelbase: a long truck pitches through less of an
			// angle for the same travel at her axles.)
			const double Rock = (Hi - Lo) * Pie / 180 * Sim.Kit().Wheelbase;
			if (Verbose) std::printf("  change up 1-2: pitch %+.2f to %+.2f deg, her axles rock %.1f cm against each other\n", Lo, Hi, Rock * 100);
			SIMTEST_CHECK(At >= 0 && Rock > 0.03, (P + "through a change up she rocks on her springs (3 cm at her axles)").c_str());
		}

		// Laden: 5 t over her back axles.
		if (Kd.Big)
		{
			double Z = Spec.Rear.Z;
			if (Spec.HasRear2) Z = (Z + Spec.Rear2.Z) / 2;
			TruckState d = Settled(Sim, G, 5000, V3(0, 1, Z));
			double Least = 1e9;
			for (const WheelState& W : d.Wheels) Least = std::fmin(Least, W.Length);
			if (Verbose) std::printf("  5 t over her back axles: shortest spring %.3f m (stops at %.2f)\n", Least, Su.MinLength);
			SIMTEST_CHECK(Least > Su.MinLength + 0.03, (P + "carrying 5 t she stands off her bump stops").c_str());
		}
	}
	return SimTest::Finish("ride_test");
}

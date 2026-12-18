// Rocks and dead wood (environment plan E3, Docs/RocksAndDeadWood.md, Tools/map/make_rocks.py): the estate's rocks
// and dead wood load; what a wheel climbs is found where it is drawn, the same every time (co-op), proud of the
// ground; a log lies along its yaw; a windblow's root plate is a solid upright; no solid run is longer than the
// way-through rule allows; and a Ranger driven at a log climbs over it (and doesn't when the log is taken away).
// Run from the repository root (ctest does).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Foliage/EstateTrees.h"
#include "Map/EstateGround.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "simtest.h"

using namespace DeadIronSim;
using EShape = FTreeModel::EShape;

// A Ranger driven at (x, z) along unit (dx, dz), 4WD, first gear, half throttle, for `Secs`: how far it went and
// the most its body rose above where it started.
struct FRun
{
	double Moved = 0, Rise = 0;
};
static FRun Drive(const FEstateGround& G, const SimWorld& World, const VehicleSpec& Spec, double X, double Z, double Dx, double Dz, double Secs)
{
	TruckSim Sim(Spec, World);
	TruckState T = Sim.NewTruck("ranger", X, Z, std::atan2(-Dx, -Dz), G);
	double Y0 = 0, Rise = 0;
	for (int Tick = 0; Tick < int(60 * Secs); ++Tick)
	{
		T.Master = true;
		T.Starter = !T.Engine.Running && Tick < 240;
		if (Tick > 240) { T.Handbrake = false; T.Gear = 1; T.Range = 1; T.Throttle = 0.5; T.FourWD = true; }
		for (int K = 0; K < 4; ++K) Sim.Step(T, 1.0 / 240, G);
		if (Tick == 240) Y0 = T.Pos.y - G.Height(T.Pos.x, T.Pos.z);
		if (Tick > 240) Rise = std::max(Rise, (T.Pos.y - G.Height(T.Pos.x, T.Pos.z)) - Y0);
	}
	FRun R;
	R.Moved = (T.Pos.x - X) * Dx + (T.Pos.z - Z) * Dz;
	R.Rise = Rise;
	return R;
}

int main()
{
	std::string Err;
	SIMTEST_SECTION("Loads");
	FEstateGround G;
	SIMTEST_CHECK(G.Load("Data/Maps/Estate", &Err), ("the estate's ground loads " + Err).c_str());
	FEstateTrees Rocks, Wood;
	const bool RO = Rocks.Load("Data/Maps/Estate/Rocks", &Err);
	SIMTEST_CHECK(RO, ("the rocks load " + Err).c_str());
	const bool WO = Wood.Load("Data/Maps/Estate/DeadWood", &Err);
	SIMTEST_CHECK(WO, ("the dead wood loads " + Err).c_str());
	if (!RO || !WO) return SimTest::Finish("clutter_test");
	std::printf("  rocks %zu (%zu solid, %zu a wheel climbs); dead wood %zu (%zu solid, %zu a wheel climbs)\n", Rocks.Trees.size(),
				Rocks.NumSolid(), Rocks.NumRide(), Wood.Trees.size(), Wood.NumSolid(), Wood.NumRide());
	SIMTEST_CHECK(Rocks.Trees.size() > 20000 && Rocks.NumRide() > 20000, "over 20,000 rocks, a wheel climbs them");
	SIMTEST_CHECK(Wood.Trees.size() > 300000, "a felled estate: over 300,000 stumps and logs");
	int Shapes[5] = {0, 0, 0, 0, 0};
	for (const FTree& T : Wood.Trees) ++Shapes[int(Wood.Models[T.Model].Shape)];
	SIMTEST_CHECK(Shapes[int(EShape::Stump)] > 100000 && Shapes[int(EShape::Log)] > 200 && Shapes[int(EShape::Windblow)] > 50,
				  "stumps, logs and windblown trees all lie somewhere");
	SIMTEST_CHECK(std::all_of(Rocks.Trees.begin(), Rocks.Trees.end(), [&](const FTree& T) { return Rocks.Models[T.Model].Shape == EShape::Dome; }), "every rock is a dome");

	SIMTEST_SECTION("What a wheel climbs: where it lies, proud of the ground, the same every time");
	{
		int Missing = 0, Sunk = 0, Tall = 0, N = 0;
		auto Survey = [&](const FEstateTrees& S) {
			for (size_t K = 0; K < S.Trees.size(); K += 97)
			{
				const FTree& T = S.Trees[K];
				if (!T.IsRide()) continue;
				++N;
				double Top;
				if (!S.ClutterTop(T.X, T.Z, Top)) { ++Missing; continue; }
				const double Proud = Top - G.Height(T.X, T.Z);
				if (Proud < 0.05) ++Sunk;
				if (Proud > 4.0) ++Tall;
			}
		};
		Survey(Rocks);
		Survey(Wood);
		std::printf("  %d surveyed: %d not found at their middle, %d barely proud, %d over 4 m\n", N, Missing, Sunk, Tall);
		SIMTEST_CHECK(Missing == 0, "every piece a wheel climbs is found at its middle");
		SIMTEST_CHECK(Sunk < N / 20, "almost every one stands proud of the ground");
		SIMTEST_CHECK(Tall == 0, "none stands taller than 4 m above it");
		// (Co-op: map data, no randomness at run time.)
		bool Same = true;
		for (double X = 3000; X < 3200; X += 0.37)
		{
			double A = -1, B = -1;
			const bool HA = Wood.ClutterTop(X, -900, A), HB = Wood.ClutterTop(X, -900, B);
			Same = Same && HA == HB && A == B;
		}
		SIMTEST_CHECK(Same, "the same answer every time");
	}

	SIMTEST_SECTION("Lying wood lies along its yaw; a windblow's plate is solid");
	const FTree* Log = nullptr;
	{
		const FTree* Blow = nullptr;
		for (const FTree& T : Wood.Trees)
		{
			const FTreeModel& M = Wood.Models[T.Model];
			if (!Blow && M.Shape == EShape::Windblow) Blow = &T;
			// A solid log on near-level ground, 10 m clear of anything else solid: the drive below.
			// (Not one of the forest's own windblown trees, bit 2: those lie in a plantation's pocket, among standing trees.)
			if (!Log && M.Shape == EShape::Log && T.IsSolid() && !(T.Flags & 4) && Wood.TrunkRadius(T) >= 0.15)
			{
				double Dx, Dz, Half;
				Wood.Axis(T, Dx, Dz, Half);
				if (Half < 2.5) continue;
				const double Nx = -Dz, Nz = Dx;
				bool Flat = true;
				for (double S = -12; S <= 12 && Flat; S += 2)
					Flat = std::fabs(G.Height(T.X + Nx * S, T.Z + Nz * S) - G.Height(T.X, T.Z)) < 0.06 * std::fabs(S) + 0.3;
				// (Smooth ground either side, so the lift is the log's: clear-fell's stumps and tussocks lift a truck too.)
				if (Flat && G.FeelAt(T.X, T.Z).Bump > 0.1) Flat = false;
				std::vector<Obstacle> Os;
				G.ObstaclesNear(T.X, T.Z, 12, Os);
				if (Flat && Os.empty()) Log = &T;
			}
		}
		SIMTEST_CHECK(Blow != nullptr, "a windblown tree");
		if (Blow)
		{
			double Dx, Dz, Half, Px, Pz, Pr, Top;
			Wood.Axis(*Blow, Dx, Dz, Half);
			Wood.PlateAt(*Blow, Px, Pz, Pr);
			std::vector<Obstacle> Os;
			Wood.ObstaclesNear(Px, Pz, 2, Os);
			bool Found = false;
			for (const Obstacle& O : Os) Found = Found || (std::hypot(O.X - Px, O.Z - Pz) < 0.01 && std::fabs(O.R - Pr) < 0.01);
			SIMTEST_CHECK(Found, "its root plate is a solid upright at its butt");
			SIMTEST_CHECK(Wood.ClutterTop(Blow->X + Dx * Half * 0.6, Blow->Z + Dz * Half * 0.6, Top), "a wheel climbs its trunk");
		}
		SIMTEST_CHECK(Log != nullptr, "a solid log on open, level ground");
	}

	SIMTEST_SECTION("A Ranger climbs over a log (and not over thin air)");
	if (Log)
	{
		SimWorld World;
		VehicleSpec Spec;
		const bool L = SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err) && VehicleSpec::LoadFile("Data/Sim/Vehicles/ranger.json", Spec, &Err);
		SIMTEST_CHECK(L, ("the Ranger's spec loads " + Err).c_str());
		if (L)
		{
			double Dx, Dz, Half;
			Wood.Axis(*Log, Dx, Dz, Half);
			const double Nx = -Dz, Nz = Dx;
			const double Sx = Log->X - Nx * 9, Sz = Log->Z - Nz * 9;
			const FRun Bare = Drive(G, World, Spec, Sx, Sz, Nx, Nz, 16);
			G.AddClutterSource(&Wood);
			const FRun Over = Drive(G, World, Spec, Sx, Sz, Nx, Nz, 16);
			G.RemoveClutterSource(&Wood);
			std::printf("  log %.2f m thick: without it the body rose %.2f m and she went %.1f m; with it %.2f m and %.1f m\n",
						2 * Wood.TrunkRadius(*Log), Bare.Rise, Bare.Moved, Over.Rise, Over.Moved);
			SIMTEST_CHECK(Bare.Moved > 14 && Over.Moved > 14, "she gets past it (it is a log, not a wall)");
			SIMTEST_CHECK(Over.Rise > Bare.Rise + 0.08, "and is lifted climbing over it");
		}
	}

	SIMTEST_SECTION("Always a way through: no run of solid things longer than 16 m with no gap a truck fits");
	{
		// Solid uprights (rocks, root plates) on the E0 patch, linked where closer than 3.2 m clear: the biggest
		// linked run's span.
		std::vector<Obstacle> Os;
		Rocks.ObstaclesNear(3500, -900, 500, Os);
		// (The forest's own windblow pockets, bit 2, are gone round, not thinned (Docs/Forest.md, make_rocks.py): they
		// lie in tall timber, which no truck crosses anyway, so they are left out of the rule.)
		for (const FTree& T : Wood.Trees)
		{
			if (!T.IsSolid() || (T.Flags & 4) || std::fabs(T.X - 3500) > 500 || std::fabs(T.Z + 900) > 500) continue;
			if (Wood.Models[T.Model].Shape == EShape::Windblow)
			{
				double Px, Pz, Pr;
				Wood.PlateAt(T, Px, Pz, Pr);
				Os.push_back({Px, Pz, Pr});
			}
			else
				Os.push_back({double(T.X), double(T.Z), Wood.TrunkRadius(T)});
		}
		const size_t N = Os.size();
		std::vector<int> Parent(N);
		for (size_t I = 0; I < N; ++I) Parent[I] = int(I);
		auto Find = [&](int A) { while (Parent[size_t(A)] != A) A = Parent[size_t(A)] = Parent[size_t(Parent[size_t(A)])]; return A; };
		for (size_t I = 0; I < N; ++I)
			for (size_t J = I + 1; J < N; ++J)
				if (std::hypot(Os[I].X - Os[J].X, Os[I].Z - Os[J].Z) - Os[I].R - Os[J].R < 3.19) Parent[size_t(Find(int(I)))] = Find(int(J));
		double Worst = 0;
		for (size_t I = 0; I < N; ++I)
			for (size_t J = I + 1; J < N; ++J)
				if (Find(int(I)) == Find(int(J))) Worst = std::max(Worst, std::hypot(Os[I].X - Os[J].X, Os[I].Z - Os[J].Z) + Os[I].R + Os[J].R);
		std::printf("  %zu solid uprights on the E0 patch; the longest linked run spans %.1f m\n", N, Worst);
		SIMTEST_CHECK(N > 50, "the patch has its boulders");
		SIMTEST_CHECK(Worst <= 16.0 * 1.5, "no linked run much longer than the rule's 16 m (its box diagonal)");
	}
	return SimTest::Finish("clutter_test");
}

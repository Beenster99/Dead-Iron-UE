// The ground types (environment plan E1, Docs/GroundTypes.md, Tools/map/ground_types.py): the estate's type map
// loads beside its ground, each type does what its row says to a tyre (softness, the rain, grip, lumps), the
// lumps are the same every time they are asked (co-op), and a truck driven across different kinds of open
// ground feels them: a rougher ride on tussock than on pasture, less grip in bog. Run from the repository root.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Map/EstateGround.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "simtest.h"

using namespace DeadIronSim;

static const char* Dir = "Data/Maps/Estate";

// The ids (ground_types.py TYPES).
enum { Made = 0, Pasture, Tussock, Heather, Bog, Bracken, Boulder, Crag, Burn, Plantation, Clearfell, Broadleaf, Shore, Water };

// A run of `Len` m eastward on nearly level ground that is all type `Ty`: its west end, or false.
static bool FindRun(const FEstateGround& G, int Ty, double Len, double& OutX, double& OutZ)
{
	const int N = int(Len / G.CellSize);
	for (int J = 200; J < G.Nz - 200; J += 7)
		for (int I = 200; I < G.Nx - 200 - N; I += 5)
		{
			if (G.TypeAtPoint(I, J) != Ty) continue;
			bool bOk = true;
			const double H0 = G.At(I, J);
			for (int K = 0; K <= N && bOk; ++K)
				for (int Dj = -3; Dj <= 3 && bOk; ++Dj)
					bOk = G.TypeAtPoint(I + K, J + Dj) == Ty && std::fabs(G.At(I + K, J + Dj) - H0) < 0.03 * Len;
			if (!bOk) continue;
			OutX = G.X0 + I * G.CellSize;
			OutZ = G.Z0 + J * G.CellSize;
			return true;
		}
	return false;
}

struct FRide
{
	double Moved = 0, Bounce = 0;
};

// A Ranger driven east in four-wheel drive, first gear, half throttle, for 20 s from (x, z): how far it went, and how much it was
// thrown up and down (the RMS of its vertical speed).
static FRide Drive(const FEstateGround& G, const SimWorld& World, const VehicleSpec& Spec, double X, double Z)
{
	TruckSim Sim(Spec, World);
	TruckState T = Sim.NewTruck("ranger", X, Z, 0.5 * 3.14159265358979, G);
	double Sum = 0;
	int Count = 0;
	for (int Tick = 0; Tick < 60 * 24; ++Tick)
	{
		T.Master = true;
		T.Starter = !T.Engine.Running && Tick < 240;
		if (Tick > 240) { T.Handbrake = false; T.Gear = 1; T.Range = 1; T.Throttle = 0.5; T.FourWD = true; }
		for (int K = 0; K < 4; ++K) Sim.Step(T, 1.0 / 240, G);
		if (Tick > 300) { Sum += T.Vel.y * T.Vel.y; ++Count; }
	}
	FRide R;
	R.Moved = std::hypot(T.Pos.x - X, T.Pos.z - Z);
	R.Bounce = Count ? std::sqrt(Sum / Count) : 0;
	return R;
}

int main()
{
	std::string Err;
	SIMTEST_SECTION("The type map loads beside the ground");
	FEstateGround G;
	const bool Ok = G.Load(Dir, &Err);
	SIMTEST_CHECK(Ok, ("the estate's ground loads " + Err).c_str());
	if (!Ok) return SimTest::Finish("ground_types_test");
	SIMTEST_CHECK(G.HasTypes() && G.TypeCount == 17, "17 ground types, every point typed");
	std::vector<int> Count(32, 0);
	for (int J = 0; J < G.Nz; J += 4)
		for (int I = 0; I < G.Nx; I += 4) ++Count[size_t(G.TypeAtPoint(I, J))];
	for (int K = 1; K <= 12; ++K) SIMTEST_CHECK(Count[size_t(K)] > 0, ("type " + std::to_string(K) + " lies somewhere on the estate").c_str());
	// (E4, Docs/Forest.md) The plantations' rides and firebreaks are ground of their own, the way through the trees.
	SIMTEST_CHECK(Count[14] > 0, "the plantations have rides (type 14)");
	// (Motorbikes M5, Docs/Trails.md) The trails are worn in: paths, and rocky paths (on every point, not every 4th).
	{
		int Paths = 0, Rocky = 0;
		for (int J = 0; J < G.Nz; ++J)
			for (int I = 0; I < G.Nx; ++I)
			{
				const int T = G.TypeAtPoint(I, J);
				Paths += T == 15;
				Rocky += T == 16;
			}
		SIMTEST_CHECK(Paths > 10000 && Rocky > 500, ("the trails are worn into the ground: " + std::to_string(Paths) + " path points, " + std::to_string(Rocky) + " rocky").c_str());
		SIMTEST_CHECK(G.TypeFeel[15].Soft < 0 && G.TypeFeel[15].Bump < G.TypeFeel[Tussock].Bump && G.TypeFeel[16].Hidden > 0.5,
		              "a path is firmer and smoother than the hill; a rocky path's lumps are stones");
	}
	// The ways are made ground, as the map's classes say.
	int Ways = 0, WaysMade = 0;
	for (int J = 0; J < G.Nz; J += 9)
		for (int I = 0; I < G.Nx; I += 9)
			if (G.ClassAtPoint(I, J) == ClassTrack || G.ClassAtPoint(I, J) == ClassRoad) { ++Ways; WaysMade += G.TypeAtPoint(I, J) == Made; }
	SIMTEST_CHECK(Ways > 0 && WaysMade == Ways, "every track and road point is made ground");
	// The E0 proof patch (1 km round sim (3500, -900)) holds a burn, bog, crag, boulders, heather, tussock and bracken.
	{
		std::vector<int> P(32, 0);
		for (double Z = -1400; Z <= -400; Z += 4)
			for (double X = 3000; X <= 4000; X += 4) ++P[size_t(G.TypeAt(X, Z))];
		SIMTEST_CHECK(P[Burn] && P[Bog] && P[Crag] && P[Boulder] && P[Heather] && P[Tussock] && P[Bracken], "the E0 patch has its burn, bog, crag, boulders, heather, tussock and bracken");
	}

	SIMTEST_SECTION("Each type does what its row says");
	{
		SIMTEST_CHECK(G.TypeFeel[Bog].Grip < G.TypeFeel[Pasture].Grip && G.TypeFeel[Heather].Grip > G.TypeFeel[Pasture].Grip, "bog grips less than pasture, heather more");
		SIMTEST_CHECK(G.TypeFeel[Tussock].Bump > G.TypeFeel[Pasture].Bump && G.TypeFeel[Clearfell].Bump > G.TypeFeel[Heather].Bump, "tussock lumpier than pasture, clear-fell than heather");
		double Bx, Bz, Hx, Hz;
		const bool bBog = FindRun(G, Bog, 30, Bx, Bz), bHeath = FindRun(G, Heather, 30, Hx, Hz);
		SIMTEST_CHECK(bBog && bHeath, "a level stretch of bog and of heather");
		if (bBog && bHeath)
		{
			const double SB = G.Softness(Bx + 10, Bz), SH = G.Softness(Hx + 10, Hz);
			std::printf("  softness dry: bog %.2f, heather %.2f; grip: bog %.2f, heather %.2f\n", SB, SH, G.GripScale(Bx + 10, Bz), G.GripScale(Hx + 10, Hz));
			SIMTEST_CHECK(SB > SH + 0.2, "bog is much softer than heather");
			SIMTEST_CHECK(G.GripScale(Bx + 10, Bz) < G.GripScale(Hx + 10, Hz), "and grips less");
			// After heavy rain bog swells more than heather (its 'wet' share).
			FGroundWetness W;
			W.Open = W.Forest = 0.95;
			G.SetWetness(W);
			const double WB = G.Softness(Bx + 10, Bz), WH = G.Softness(Hx + 10, Hz);
			std::printf("  softness after rain: bog %.2f (+%.2f), heather %.2f (+%.2f)\n", WB, WB - SB, WH, WH - SH);
			SIMTEST_CHECK(WB > SB && WH > SH, "rain softens both");
			W.Open = W.Forest = FEstateGround::NormalWet;
			G.SetWetness(W);
		}
	}

	SIMTEST_SECTION("Lumps: where they should be, the same every time");
	{
		double Tx, Tz, Px, Pz;
		const bool bT = FindRun(G, Tussock, 40, Tx, Tz), bP = FindRun(G, Pasture, 40, Px, Pz);
		SIMTEST_CHECK(bT && bP, "a level stretch of tussock and of pasture");
		if (bT && bP)
		{
			auto Survey = [&](double X0, double Z0, double& Mean, double& Most) {
				Mean = Most = 0;
				int N = 0;
				for (double Z = Z0 - 4; Z <= Z0 + 4; Z += 0.1)
					for (double X = X0; X <= X0 + 40; X += 0.1)
					{
						const double L = G.Lumps(X, Z);
						Mean += L;
						Most = std::max(Most, L);
						++N;
					}
				Mean /= N;
			};
			double MT, XT, MP, XP;
			Survey(Tx, Tz, MT, XT);
			Survey(Px, Pz, MP, XP);
			std::printf("  lumps: tussock mean %.3f m, highest %.2f m; pasture mean %.3f m, highest %.2f m\n", MT, XT, MP, XP);
			SIMTEST_CHECK(MT > 2 * MP, "tussock is far lumpier than pasture");
			SIMTEST_CHECK(XT <= G.TypeFeel[Tussock].Bump + 1e-9 && XP <= G.TypeFeel[Pasture].Bump + 1e-9, "no lump is higher than its type's bump");
			bool bSame = true;
			for (int K = 0; K < 1000; ++K) bSame &= G.Lumps(Tx + K * 0.037, Tz + K * 0.011) == G.Lumps(Tx + K * 0.037, Tz + K * 0.011);
			SIMTEST_CHECK(bSame, "the same lump every time it is asked");
		}
		// None on made ground.
		double MaxWay = 0;
		for (int J = 0; J < G.Nz; J += 37)
			for (int I = 0; I < G.Nx; I += 37)
				if (G.TypeAtPoint(I, J) == Made) MaxWay = std::max(MaxWay, G.Lumps(G.X0 + I * G.CellSize, G.Z0 + J * G.CellSize));
		SIMTEST_NEAR(MaxWay, 0.0, 1e-12, "no lumps on the tracks and roads");
	}

	SIMTEST_SECTION("A truck feels the ground it drives over");
	{
		SimWorld World;
		VehicleSpec Spec;
		const bool L1 = SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err) && VehicleSpec::LoadFile("Data/Sim/Vehicles/ranger.json", Spec, &Err);
		SIMTEST_CHECK(L1, ("the Ranger loads " + Err).c_str());
		double Tx, Tz, Px, Pz;
		if (L1 && FindRun(G, Tussock, 60, Tx, Tz) && FindRun(G, Pasture, 60, Px, Pz))
		{
			std::printf("  tussock at (%.0f, %.0f) softness %.2f; pasture at (%.0f, %.0f) softness %.2f\n", Tx, Tz, G.Softness(Tx + 20, Tz), Px, Pz, G.Softness(Px + 20, Pz));
			const FRide RT = Drive(G, World, Spec, Tx + 4, Tz), RP = Drive(G, World, Spec, Px + 4, Pz);
			std::printf("  20 s in first: pasture %.1f m, bounce %.3f m/s; tussock %.1f m, bounce %.3f m/s\n", RP.Moved, RP.Bounce, RT.Moved, RT.Bounce);
			SIMTEST_CHECK(RP.Moved > 5 && RT.Moved > 5, "it drives on both");
			SIMTEST_CHECK(RT.Bounce > 1.3 * RP.Bounce, "the ride on tussock is rougher than on pasture");
		}
		else SIMTEST_CHECK(false, "a level 60 m of tussock and of pasture to drive on");
	}
	return SimTest::Finish("ground_types_test");
}

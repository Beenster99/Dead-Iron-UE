// The estate's trees and ground plants (Source/DeadIron/Sim/Foliage): they load; every tree stands on
// the ground as the terrain draws it, never on a track, road, yard or burn bed, nor in the yard the
// trucks start in; the trucks meet the solid trunks through FEstateGround's obstacle sources; the
// winch finds trees to anchor to; the plants scatter the same every time and without seams between
// squares, nothing grows on the ways, and a lower density only takes plants away. Run from the
// repository root (ctest does).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "Foliage/EstateTrees.h"
#include "Foliage/GroundCover.h"
#include "Map/EstateGround.h"
#include "Vehicle/SimJson.h"
#include "simtest.h"

using namespace DeadIronSim;

static double Ms(std::chrono::steady_clock::time_point T0)
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
}

int main()
{
	std::string Err;
	SIMTEST_SECTION("Loads");
	FEstateGround G;
	SIMTEST_CHECK(G.Load("Data/Maps/Estate", &Err), ("the estate's ground loads " + Err).c_str());
	auto T0 = std::chrono::steady_clock::now();
	FEstateTrees Trees;
	const bool TreesOk = Trees.Load("Data/Maps/Estate/Trees", &Err);
	const double TreeMs = Ms(T0);
	SIMTEST_CHECK(TreesOk, ("the trees load " + Err).c_str());
	T0 = std::chrono::steady_clock::now();
	FGroundCover Cover;
	const bool CoverOk = Cover.Load("Data/Maps/Estate/Foliage", &Err);
	const double CoverMs = Ms(T0);
	SIMTEST_CHECK(CoverOk, ("the ground plants load " + Err).c_str());
	if (!TreesOk || !CoverOk || !G.IsLoaded()) return SimTest::Finish("foliage_test");
	std::printf("  %zu trees (%zu solid), %zu models, %.0f ms; cover %d x %d, %zu communities, %zu species, %.0f ms\n",
	            Trees.Trees.size(), Trees.NumSolid(), Trees.Models.size(), TreeMs, Cover.Nx, Cover.Nz,
	            Cover.Communities.size(), Cover.Species.size(), CoverMs);
	Json Spec;
	Json::ParseFile("Data/Maps/Estate/Trees/trees.json", Spec, nullptr);
	const Json* Counts = Spec.Get("counts");
	SIMTEST_CHECK(Counts && size_t(Counts->Num("total")) == Trees.Trees.size(), "as many trees as trees.json counts");
	SIMTEST_CHECK(Trees.Trees.size() > 500000, "a forested estate: over half a million trees");
	SIMTEST_CHECK(TreeMs < 8000 && CoverMs < 8000, "each loads in under 8 s");

	SIMTEST_SECTION("Every tree on the ground, off the ways");
	{
		Json Fe;
		Json::ParseFile("Data/Maps/Estate/features.json", Fe, nullptr);
		const Json* Yard = Fe.Get("sites") ? Fe.Get("sites")->Get("yard") : nullptr;
		const double Yx = Yard ? Yard->Num("x") : 1e9, Yz = Yard ? Yard->Num("z") : 1e9, Yr = Yard ? Yard->Num("radius", 34) : 0;
		size_t OnWay = 0, InYard = 0, Floating = 0, Buried = 0, OffField = 0, Wrong = 0;
		double WorstFloat = 0, WorstBury = 0;
		for (int J = 0; J < Trees.ChunksZ; ++J)
			for (int I = 0; I < Trees.ChunksX; ++I)
			{
				const auto R = Trees.Chunk(I, J);
				for (size_t K = R.Begin; K < R.End; ++K)
				{
					const FTree& T = Trees.Trees[K];
					int Ci, Cj;
					Trees.ChunkOf(T.X, T.Z, Ci, Cj);
					if (Ci != I || Cj != J) ++Wrong;
					if (std::abs(T.X) > 5000 || std::abs(T.Z) > 5000) { ++OffField; continue; }
					const int C = G.ClassAt(T.X, T.Z);
					if (C == ClassTrack || C == ClassRoad || C == ClassYard || C == ClassBed || C == ClassBridge || C == ClassSeabed) ++OnWay;
					if (std::hypot(T.X - Yx, T.Z - Yz) < Yr) ++InYard;
					const double Gh = G.SurveyHeight(T.X, T.Z);
					// The foot is sunk below the ground under the trunk: never above it, and not lost under it.
					if (T.Y > Gh + 0.01) ++Floating, WorstFloat = std::max(WorstFloat, T.Y - Gh);
					const double Deep = Gh - T.Y - 0.04 * Trees.TreeHeight(T);
					if (Deep > 1.2) ++Buried, WorstBury = std::max(WorstBury, Deep);
				}
			}
		std::printf("  on a way %zu, in the yard %zu, floating %zu (worst %.2f m), sunk too deep %zu (worst %.2f m)\n",
		            OnWay, InYard, Floating, WorstFloat, Buried, WorstBury);
		SIMTEST_CHECK(Wrong == 0 && OffField == 0, "every tree in its own chunk, on the field");
		SIMTEST_CHECK(OnWay == 0, "no tree on a track, road, yard, burn bed, bridge or the sea");
		SIMTEST_CHECK(InYard == 0, "no tree in the yard");
		SIMTEST_CHECK(Floating == 0, "no tree's foot above the ground as drawn");
		SIMTEST_CHECK(Buried < Trees.Trees.size() / 1000, "almost no foot sunk more than its trunk's buried length (1.2 m)");
	}

	SIMTEST_SECTION("The trucks meet the trunks; the winch finds trees");
	{
		// A solid tree in the middle of the field's plantations.
		const FTree* Pick = nullptr;
		for (const FTree& T : Trees.Trees)
			if (T.IsSolid() && Trees.Models[T.Model].Species == "spruce" && std::abs(T.X) < 3000 && std::abs(T.Z) < 3000) { Pick = &T; break; }
		SIMTEST_CHECK(Pick != nullptr, "a solid spruce in the middle of the field");
		if (Pick)
		{
			std::vector<Obstacle> Out;
			G.ObstaclesNear(Pick->X, Pick->Z, 3.0, Out);
			const size_t Before = Out.size();
			G.AddObstacleSource(&Trees);
			G.ObstaclesNear(Pick->X, Pick->Z, 3.0, Out);
			bool Found = false;
			for (const Obstacle& O : Out)
				if (std::abs(O.X - Pick->X) < 1e-3 && std::abs(O.Z - Pick->Z) < 1e-3) Found = O.R > 0.05 && O.R < 1.5;
			SIMTEST_CHECK(Out.size() > Before && Found, "the ground hands the trucks the trunk (a sensible radius)");
			G.RemoveObstacleSource(&Trees);
			G.ObstaclesNear(Pick->X, Pick->Z, 3.0, Out);
			SIMTEST_CHECK(Out.size() == Before, "and stops when the trees go");
			const long long A = Trees.NearestAnchor(Pick->X + 0.5, Pick->Z, 5.0);
			SIMTEST_CHECK(A >= 0 && Trees.Trees[size_t(A)].IsSolid(), "the winch finds a tree to anchor to");
			T0 = std::chrono::steady_clock::now();
			size_t N = 0;
			for (int K = 0; K < 20000; ++K)
			{
				Trees.ObstaclesNear(Pick->X + (K % 100) * 0.3, Pick->Z + (K / 100) * 0.3, 4.0, Out);
				N += Out.size();
				Out.clear();
			}
			std::printf("  20,000 obstacle queries in a plantation: %.1f ms (%.1f trunks each)\n", Ms(T0), N / 20000.0);
		}
	}

	SIMTEST_SECTION("The ground plants");
	{
		auto Height = [&G](double X, double Z) { return G.SurveyHeight(X, Z); };
		// Somewhere with moor, forest and a track: around the quarry.
		const double Sx = -500, Sz = 1500, Size = 64;
		std::vector<FPlant> A, B;
		T0 = std::chrono::steady_clock::now();
		Cover.ScatterAll(Sx, Sz, Size, Height, 1.0, A);
		const double ScatterMs = Ms(T0);
		Cover.ScatterAll(Sx, Sz, Size, Height, 1.0, B);
		bool Same = A.size() == B.size();
		for (size_t K = 0; Same && K < A.size(); ++K) Same = A[K].X == B[K].X && A[K].Z == B[K].Z && A[K].Species == B[K].Species && A[K].Scale == B[K].Scale;
		std::printf("  a 64 m square: %zu plants in %.1f ms\n", A.size(), ScatterMs);
		SIMTEST_CHECK(A.size() > 1000, "a 64 m square of hill grows over a thousand plants");
		SIMTEST_CHECK(Same, "the same plants every time");
		SIMTEST_CHECK(ScatterMs < 200, "scattered in under 200 ms");
		// Four 32 m squares make the same plants as the 64 m one.
		std::vector<FPlant> Q;
		for (int K = 0; K < 4; ++K) Cover.ScatterAll(Sx + (K % 2) * 32, Sz + (K / 2) * 32, 32, Height, 1.0, Q);
		auto Key = [](const FPlant& P) { return std::make_tuple(std::lround(P.X * 1000), std::lround(P.Z * 1000), int(P.Species)); };
		std::set<std::tuple<long, long, int>> Sa, Sq;
		for (const FPlant& P : A) Sa.insert(Key(P));
		for (const FPlant& P : Q) Sq.insert(Key(P));
		SIMTEST_CHECK(Sa == Sq && Q.size() == A.size(), "no seams: four 32 m squares grow exactly the 64 m square's plants");
		// Nothing on the ways or in burns; feet on the ground.
		size_t Bad = 0, Off = 0;
		for (const FPlant& P : A)
		{
			const int C = G.ClassAt(P.X, P.Z);
			if (C == ClassTrack || C == ClassRoad || C == ClassYard || C == ClassBed || C == ClassBridge) ++Bad;
			const double Gh = G.SurveyHeight(P.X, P.Z);
			if (P.Y > Gh + 1e-3 || P.Y < Gh - 0.4) ++Off;
		}
		SIMTEST_CHECK(Bad == 0, "nothing grows on a track, road, yard or burn bed");
		SIMTEST_CHECK(Off == 0, "every plant's foot just under the ground as drawn");
		// Half the density: a subset.
		std::vector<FPlant> H;
		Cover.ScatterAll(Sx, Sz, Size, Height, 0.5, H);
		std::set<std::tuple<long, long, int>> Sh;
		for (const FPlant& P : H) Sh.insert(Key(P));
		bool Subset = true;
		for (const auto& K : Sh) Subset = Subset && Sa.count(K);
		SIMTEST_CHECK(Subset && H.size() < A.size() * 0.7, "half the density keeps a subset of the plants");
		// Per species, so the numbers show.
		std::map<std::string, int> Per;
		for (const FPlant& P : A) Per[Cover.Species[P.Species].Name]++;
		for (const auto& [N, C] : Per) std::printf("    %-16s %d\n", N.c_str(), C);
		// Off the field: none.
		std::vector<FPlant> Out;
		Cover.ScatterAll(5100, 0, 64, Height, 1.0, Out);
		SIMTEST_CHECK(Out.empty(), "nothing off the field");
	}
	return SimTest::Finish("foliage_test");
}

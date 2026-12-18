// A pack the map baker made (Tools/mapbaker/test_bake.py --keep), read by the game's own readers: map.json
// as a baked map, a fingerprint, its ground keeping the ground contract, its trees and ground plants.
// CI's mapbaker job builds and runs this; by hand: baked_pack_check <pack folder>.
#include <cmath>
#include <cstdio>
#include <string>

#include "Foliage/EstateTrees.h"
#include "Foliage/GroundCover.h"
#include "Map/EstateGround.h"
#include "Map/GroundMesher.h"
#include "Map/MapPack.h"
#include "Map/Trails.h"
#include "Vehicle/SimJson.h"
#include "simtest.h"

using namespace DeadIronSim;

int main(int argc, char** argv)
{
	if (argc < 2) { std::printf("usage: baked_pack_check <pack folder>\n"); return 2; }
	const std::string Dir = argv[1];
	std::string Err;
	SIMTEST_SECTION("map.json");
	MapPack P;
	const bool PackOk = P.Load(Dir, &Err);
	SIMTEST_CHECK(PackOk, ("the pack's map.json reads " + Err).c_str());
	if (!PackOk) return SimTest::Finish("baked_pack_check");
	SIMTEST_CHECK(P.Baked && P.Level == MapPack::BakedLevel, "a baked map, drawn in the baked level");
	SIMTEST_CHECK(MapPack::Check(Dir, &Err), ("the pack has what a map needs " + Err).c_str());
	const std::string Fp = MapPack::Fingerprint(Dir);
	SIMTEST_CHECK(Fp.size() == 16 && Fp == MapPack::Fingerprint(Dir), "a steady fingerprint");
	std::printf("  %s '%s', fingerprint %s\n", P.Id.c_str(), P.Name.c_str(), Fp.c_str());

	SIMTEST_SECTION("The ground");
	FEstateGround G;
	const bool Ok = G.Load(Dir, &Err);
	SIMTEST_CHECK(Ok, ("the ground loads " + Err).c_str());
	if (!Ok) return SimTest::Finish("baked_pack_check");
	SIMTEST_CHECK(G.Nx == 2001 && G.Nz == 2001 && G.Cell() == 2.0, "4 km on the 2 m grid");
	// Its ways start worn (Sim/Map/WornWays, Docs/Ground.md "Worn ways"), as the estate's do.
	{
		Json Fe;
		const Json* Ws = Json::ParseFile(Dir + "/features.json", Fe, nullptr) ? Fe.Get("ways") : nullptr;
		const int Ways = Ws ? int(Ws->A.size()) : 0;
		std::printf("  %d ways, %d worn in\n", Ways, G.Worn.WayCount());
		SIMTEST_CHECK(Ways == 0 || G.Worn.WayCount() > 0, "a baked map's ways are worn in too");
	}
	double Lo = 1e9, Hi = -1e9;
	bool Finite = true;
	for (int J = 0; J < G.Nz; J += 7)
		for (int I = 0; I < G.Nx; I += 7)
		{
			const double H = G.At(I, J);
			Finite = Finite && std::isfinite(H);
			Lo = std::min(Lo, H), Hi = std::max(Hi, H);
		}
	SIMTEST_CHECK(Finite && Hi - Lo > 50 && Hi - Lo < 1000, "real heights everywhere, a hillside's worth");
	FEstateSurvey Survey(G);
	const double X = G.X0 + 1000 * 2.0, Z = G.Z0 + 1000 * 2.0;
	SIMTEST_NEAR(Survey.Height(X, Z), G.At(1000, 1000), 1e-9, "the survey is the ground (the ground contract)");

	// Drawn in the game in chunks of mixed detail (Sim/Map/GroundMesher): no crack between any two (holes in the hills).
	{
		GroundChunkSpec Sk;
		Sk.Skirt = 1.0;
		const int Steps[] = {1, 2, 4, 8, 16};
		double Worst = 0;
		for (int A : Steps)
			for (int B : Steps)
				if (A < B) Worst = std::max(Worst, GroundSkirtGap(G, 125, A, B, Sk));
		SIMTEST_CHECK(Worst <= 0.0, ("no gap between chunks at any two steps (worst " + std::to_string(Worst) + " m out of the skirts)").c_str());
	}

	// The made map's places (Tools/mapbaker/make_places.py): the trucks meet their walls (obstacles_places.json).
	{
		size_t Seen = 0;
		std::vector<Obstacle> Near;
		for (double Qz = -1500; Qz <= 1500; Qz += 1000)
			for (double Qx = -1500; Qx <= 1500; Qx += 1000)
			{
				G.ObstaclesNear(Qx, Qz, 710, Near);   // (at most 1 km at a time)
				Seen += Near.size();
			}
		SIMTEST_CHECK(Seen > 20, "the places' walls are obstacles to the trucks");
	}

	SIMTEST_SECTION("The trees and ground plants");
	FEstateTrees T;
	const bool TOk = T.Load(Dir + "/Trees", &Err);
	SIMTEST_CHECK(TOk && T.Trees.size() > 1000 && T.NumSolid() > 0, ("the trees load " + Err).c_str());
	if (TOk)
	{
		SIMTEST_CHECK(T.ChunksX == 4 && T.ChunksZ == 4 && T.X0 == G.X0, "in the map's own 1 km chunks");
		size_t Off = 0, Low = 0;
		for (const FTree& Tr : T.Trees)
		{
			if (Tr.Model >= T.Models.size() || std::abs(Tr.X) > 2000 || std::abs(Tr.Z) > 2000) ++Off;
			else if (Tr.Y > G.Height(Tr.X, Tr.Z) + 0.01 || Tr.Y < G.Height(Tr.X, Tr.Z) - 3.0) ++Low;
		}
		SIMTEST_CHECK(Off == 0, "every tree a known model, on the field");
		SIMTEST_CHECK(Low == 0, "every tree's foot just under the ground");
	}
	FGroundCover C;
	const bool COk = C.Load(Dir + "/Foliage", &Err);
	SIMTEST_CHECK(COk && !C.Species.empty() && !C.Communities.empty(), ("the ground plants load " + Err).c_str());
	if (COk)
	{
		int Some = 0;
		for (int K = 0; K < 50; ++K) Some += C.CommunityAt(-1800.0 + K * 70.0, 300.0) > 0 ? 1 : 0;
		SIMTEST_CHECK(Some > 25, "plants grow across the field");
	}

	// (Motorbikes M5, Docs/Trails.md) Its trails, as the estate's: they read, and the ground under them is their type.
	SIMTEST_SECTION("The trails");
	FTrails Tr;
	const bool TrOk = Tr.Load(Dir + "/Trails/trails.json", &Err);
	SIMTEST_CHECK(TrOk && Tr.All().size() >= 10, ("the trails read " + Err).c_str());
	if (TrOk && !Tr.All().empty())
	{
		int On = 0, Pts = 0;
		for (const FTrails::FTrail& R : Tr.All())
			for (size_t K = 0; K < R.X.size(); K += 5, ++Pts)
			{
				const int Ty = G.TypeAt(R.X[K], R.Z[K]);
				On += Ty == 15 || Ty == 16 || Ty == 0 || Ty == 8 || Ty == 13;
			}
		SIMTEST_CHECK(On > Pts * 0.95, "the ground under a trail is its type (15 path, 16 rocky path)");
	}
	return SimTest::Finish("baked_pack_check");
}

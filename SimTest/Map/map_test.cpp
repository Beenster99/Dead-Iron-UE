// The estate's ground (Source/DeadIron/Sim/Map, Data/Maps/Estate): that it loads, keeps the ground
// contract the rut patch relies on, is the real Kintyre, and that a truck can drive out of the yard
// along its track. Run from the repository root (ctest does).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "Map/EstateGround.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "simtest.h"

using namespace DeadIronSim;

static const char* Dir = "Data/Maps/Estate";

int main()
{
	std::string Err;
	SIMTEST_SECTION("Loads");
	FEstateGround G;
	const auto T0 = std::chrono::steady_clock::now();
	const bool Ok = G.Load(Dir, &Err);
	const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
	SIMTEST_CHECK(Ok, ("the estate's ground loads " + Err).c_str());
	if (!Ok) return SimTest::Finish("map_test");
	std::printf("  %d x %d points, %.0f ms to load\n", G.Nx, G.Nz, Ms);
	SIMTEST_CHECK(G.Nx == 5001 && G.Nz == 5001 && G.Cell() == 2.0, "10 km square on the 2 m grid");
	SIMTEST_CHECK(Ms < 5000, "loads in under 5 s");

	SIMTEST_SECTION("The ground contract (Sim/Ground/GroundSurvey.h)");
	{
		// A window of the field as an FGridSurvey, the contract's reference: the same heights everywhere in it.
		const int I0 = 2000, J0 = 1500, W = 120;
		std::vector<double> Hs;
		for (int J = 0; J < W; ++J)
			for (int I = 0; I < W; ++I) Hs.push_back(G.At(I0 + I, J0 + J));
		FGridSurvey Ref(Hs, W, W, 2.0, G.X0 + I0 * 2.0, G.Z0 + J0 * 2.0);
		FEstateSurvey Survey(G);
		std::mt19937 R(3);
		std::uniform_real_distribution<double> U(0.0, (W - 1) * 2.0 - 1e-6);
		double E = 0;
		for (int K = 0; K < 20000; ++K)
		{
			const double X = G.X0 + I0 * 2.0 + U(R), Z = G.Z0 + J0 * 2.0 + U(R);
			E = std::max(E, std::abs(Survey.Height(X, Z) - Ref.Height(X, Z)));
		}
		SIMTEST_CHECK(E < 1e-9 && Survey.Cell() == 2.0, "the survey's heights are FGridSurvey's at 20,000 points");
		SIMTEST_CHECK(G.Height(-5003, 0) <= -10000 && G.Height(0, 5003) <= -10000, "off the field: no ground");
		// At the vertices exactly the stored heights; on each cell's (+x,-z)-(-x,+z) diagonal, the line between its ends.
		const double X = G.X0 + 2400 * 2.0, Z = G.Z0 + 2400 * 2.0;
		SIMTEST_NEAR(G.Height(X, Z), G.At(2400, 2400), 1e-9, "a vertex is its stored height");
		const double Mid = 0.5 * (G.At(2401, 2400) + G.At(2400, 2401));
		SIMTEST_NEAR(G.Height(X + 1.0, Z + 1.0), Mid, 1e-9, "a cell's middle lies on its (+x,-z)-(-x,+z) diagonal");
	}

	SIMTEST_SECTION("It is Kintyre");
	{
		// Beinn an Tuirc (454 m), NR 75179 36093: x = 175179 - 174000, z = 632000 - 636093. Its top is in the
		// field; search 60 m round the mapped point for the highest ground.
		double Top = -1e9;
		for (double Dx = -60; Dx <= 60; Dx += 2)
			for (double Dz = -60; Dz <= 60; Dz += 2) Top = std::max(Top, G.Height(1179 + Dx, -4093 + Dz));
		std::printf("  Beinn an Tuirc: %.1f m\n", Top);
		SIMTEST_CHECK(Top > 444 && Top < 462, "Beinn an Tuirc stands about 454 m");
		SIMTEST_CHECK(G.bHasSea && G.SeaLevel > -1 && G.SeaLevel < 2.5, "the sea is at about sea level");
		// Kilbrannan Sound off Ugadale (NR 788 285): under the sea, and the shore above it.
		SIMTEST_CHECK(G.Height(4800, 3500) < G.SeaLevel - 1.0 && G.ClassAt(4800, 3500) == ClassSeabed, "Kilbrannan Sound off Ugadale");
	}

	Json F;
	SIMTEST_CHECK(Json::ParseFile(std::string(Dir) + "/features.json", F, &Err), ("features.json reads " + Err).c_str());
	const Json* Sites = F.Get("sites");

	SIMTEST_SECTION("The yard, the tracks and the water");
	{
		const Json& Y = *Sites->Get("yard");
		const double YX = Y.Num("x"), YZ = Y.Num("z"), YR = Y.Num("radius");
		double Lo = 1e9, Hi = -1e9, MaxSoft = 0;
		int NotYard = 0;
		for (double Dx = -YR + 1; Dx <= YR - 1; Dx += 1.0)
			for (double Dz = -YR + 1; Dz <= YR - 1; Dz += 1.0)
			{
				if (Dx * Dx + Dz * Dz > (YR - 2) * (YR - 2)) continue;
				const double H = G.Height(YX + Dx, YZ + Dz);
				Lo = std::min(Lo, H), Hi = std::max(Hi, H);
				MaxSoft = std::max(MaxSoft, G.DrySoftness(YX + Dx, YZ + Dz));
				NotYard += G.ClassAt(YX + Dx, YZ + Dz) != ClassYard;
			}
		std::printf("  yard: %.2f m across its heights, softness at most %.2f\n", Hi - Lo, MaxSoft);
		SIMTEST_CHECK(Hi - Lo < 0.03, "the yard is level (within 3 cm)");
		SIMTEST_CHECK(MaxSoft < 0.06 && NotYard == 0, "the yard is hard standing");

		// Along every track: firm and gravel. Along every burn: the water never runs uphill.
		const Json* Ways = F.Get("ways");
		int Pts = 0, Soft = 0, Steep = 0;
		for (const Json& W : Ways->A)
		{
			if (W.Str("kind") != "track") continue;
			const Json& L = *W.Get("line");
			for (size_t K = 2; K + 2 < L.A.size(); ++K)
			{
				const double X = L.A[K].At(0), Z = L.A[K].At(1);
				const EGroundClass C = G.ClassAt(X, Z);
				if (C != ClassTrack) continue;   // (where a road, a ford or a bridge takes over)
				++Pts;
				// (Earth and gravel since 0.13.0 feedback: soft enough to rut, never boggy dry.)
				Soft += G.DrySoftness(X, Z) > 0.36 || G.DrySoftness(X, Z) < 0.08;
				// Across the track (2 m either side of its middle) it is a bench, not the hill's slope.
				const double Ax = L.A[K + 1].At(0) - L.A[K - 1].At(0), Az = L.A[K + 1].At(1) - L.A[K - 1].At(1);
				const double Ln = std::hypot(Ax, Az);
				if (Ln < 1e-6) continue;
				const double Nx = -Az / Ln, Nz = Ax / Ln;
				Steep += std::abs(G.Height(X + Nx * 1.5, Z + Nz * 1.5) - G.Height(X - Nx * 1.5, Z - Nz * 1.5)) > 0.6;
			}
		}
		std::printf("  tracks: %d points, %d soft, %d tilted over 1 in 5 across\n", Pts, Soft, Steep);
		SIMTEST_CHECK(Pts > 20000, "the tracks are there");
		SIMTEST_CHECK(Soft < Pts / 50, "the tracks are earth, never bog nor hard (under 2% outside 0.08..0.36 dry)");
		SIMTEST_CHECK(Steep < Pts / 50, "the tracks are level across (under 2% tilted)");

		int Uphill = 0, Streams = 0, Dry = 0, WPts = 0;
		for (const Json& S : F.Get("streams")->A)
		{
			++Streams;
			const Json& Wl = *S.Get("water");
			const Json& L = *S.Get("line");
			for (size_t K = 1; K < Wl.A.size(); ++K) Uphill += Wl.A[K].N > Wl.A[K - 1].N + 1e-6;
			for (size_t K = 0; K < L.A.size(); ++K)
			{
				const double X = L.A[K].At(0), Z = L.A[K].At(1);
				const EGroundClass C = G.ClassAt(X, Z);
				if (C != ClassBed) continue;
				++WPts;
				Dry += G.Height(X, Z) > Wl.A[K].N + 0.05;   // the bed under the water
			}
		}
		std::printf("  %d burns: %d points on their beds, %d with the bed above the water\n", Streams, WPts, Dry);
		SIMTEST_CHECK(Streams > 100 && Uphill == 0, "no burn runs uphill");
		SIMTEST_CHECK(Dry < WPts / 50, "the water lies on the burns' beds");
		int LowDeck = 0;
		for (const Json& B : F.Get("bridges")->A) LowDeck += B.Num("deck") < B.Num("water") + 0.3;
		SIMTEST_CHECK(F.Get("bridges")->Size() > 0 && LowDeck == 0, "every bridge's deck is clear of its water");
		// On a deck a wheel stands on the deck; the survey (the terrain mesh) is the channel under it.
		int DeckOk = 0, Under = 0;
		for (const FBridgeDeck& D : G.Decks)
		{
			const double Mid = D.TopAt(D.X, D.Z);
			DeckOk += std::abs(G.Height(D.X, D.Z) - Mid) < 1e-9 && G.Softness(D.X, D.Z) == 0.0 && G.Surface(D.X, D.Z) == SurfaceHard;
			Under += G.SurveyHeight(D.X, D.Z) < Mid - 0.5;
			// The deck meets its ramps: just past each end the ground is within 25 cm of the deck.
			for (double Sgn : {-1.0, 1.0})
			{
				const double Ex = D.X + D.DirX * Sgn * (D.Span / 2 + 1.0), Ez = D.Z + D.DirZ * Sgn * (D.Span / 2 + 1.0);
				DeckOk -= std::abs(G.SurveyHeight(Ex, Ez) - D.TopAt(Ex, Ez)) > 0.25;
			}
		}
		std::printf("  %zu bridges: %d on their decks and meeting their ramps, %d with the channel under them\n", G.Decks.size(), DeckOk, Under);
		SIMTEST_CHECK(DeckOk == int(G.Decks.size()) && Under == int(G.Decks.size()), "bridges: decks to drive on, ramps that meet them, the burn under them");
		SIMTEST_CHECK(F.Get("fords")->Size() > 0, "there are fords");
	}

	SIMTEST_SECTION("Weather on the ground (Dead Iron's wetSoftness)");
	{
		SIMTEST_NEAR(FEstateGround::WetSoftness(0.3, FEstateGround::NormalWet, SurfaceGrass), 0.3, 1e-12, "as made at normal wetness");
		SIMTEST_CHECK(FEstateGround::WetSoftness(0.3, 0.9, SurfaceGrass) > 0.55, "soaked grass goes soft");
		SIMTEST_NEAR(FEstateGround::WetSoftness(0.02, 0.9, SurfaceHard), 0.02, 1e-12, "tarmac doesn't");
		SIMTEST_CHECK(FEstateGround::WetSoftness(0.3, 0.1, SurfaceGrass) < 0.25, "dry weather firms it");
		const Json& Y = *Sites->Get("yard");
		const double X = Y.Num("x") + 200, Z = Y.Num("z") + 200;
		const double Before = G.Softness(X, Z);
		G.SetWetness({0.95, 0.8});
		const double After = G.Softness(X, Z);
		G.SetWetness({});
		SIMTEST_CHECK(After >= Before, "rain softens the estate");
		// A hardstanding (the shed upgrade): firm in any weather inside it, as before just outside.
		G.SetFirm({{X - 3, Z - 3, X + 3, Z + 3}});
		G.SetWetness({0.95, 0.8});
		const double OnHard = G.Softness(X, Z), Beside = G.Softness(X + 4, Z);
		G.SetWetness({});
		G.SetFirm({});
		SIMTEST_CHECK(OnHard == 0.0 && G.Softness(X, Z) == Before, "a hardstanding: no softness on it, the ground as it was once it's gone");
		SIMTEST_CHECK(Beside >= 0.0, "the ground beside a hardstanding is still the ground's");
	}

	SIMTEST_SECTION("The sites: the shed's walls stop a truck, the way out of the yard is open");
	{
		const Json* Start = F.Get("start");
		std::vector<Obstacle> Near;
		int Blocked = 0, Walls = 0, BayBlocked = 0;
		if (Start)
		{
			const double X = Start->Num("x"), Z = Start->Num("z"), A = Start->Num("yaw");
			const double Fx = -std::sin(A), Fz = -std::cos(A);
			// Where the trucks are spawned (6 to 25 m ahead, 13 m aside) and the way out: no wall there.
			for (double U = 4; U <= 30; U += 2)
				for (double V = -12; V <= 12; V += 2)
				{
					Near.clear();
					G.ObstaclesNear(X + Fx * U - Fz * V, Z + Fz * U + Fx * V, 1.5, Near);
					for (const Obstacle& O : Near)
						Blocked += std::hypot(O.X - (X + Fx * U - Fz * V), O.Z - (Z + Fz * U + Fx * V)) < O.R + 1.0;
				}
			// The lonely shed: the Yard map's barn down the left of the way out (its middle at u 1, v -22 from
			// the yard's middle, which is 4 m ahead of the start), its three walls' circles.
			Near.clear();
			G.ObstaclesNear(X + Fx * 5 - Fz * -22, Z + Fz * 5 + Fx * -22, 14, Near);
			Walls = int(Near.size());
			// Its truck bay (u -4 from the yard's middle) and the way out of its open front, towards the yard: clear.
			for (double V = -22; V <= -8; V += 1)
			{
				Near.clear();
				G.ObstaclesNear(X - Fz * V, Z + Fx * V, 1.5, Near);
				for (const Obstacle& O : Near)
					BayBlocked += std::hypot(O.X - (X - Fz * V), O.Z - (Z + Fx * V)) < O.R + 1.2;
			}
		}
		std::printf("  %d wall circles round the shed; %d in the way out\n", Walls, Blocked);
		SIMTEST_CHECK(Walls > 10, "the yard's shed is solid to the trucks");
		SIMTEST_CHECK(Blocked == 0, "the way out of the yard is clear");
		SIMTEST_CHECK(BayBlocked == 0, "the shed's truck bay and its open front are clear");
		// Another source's obstacles come after the ground's own.
		struct FOne final : IObstacleSource
		{
			void ObstaclesNear(double X, double Z, double R, std::vector<Obstacle>& Out) const override
			{
				if (std::hypot(X - 100.0, Z - 100.0) < R + 0.5) Out.push_back({100.0, 100.0, 0.5});
			}
		} One;
		Near.clear();
		G.AddObstacleSource(&One);
		G.ObstaclesNear(100.0, 100.0, 3.0, Near);
		const bool Seen = !Near.empty() && Near.back().X == 100.0;
		G.RemoveObstacleSource(&One);
		Near.clear();
		G.ObstaclesNear(100.0, 100.0, 3.0, Near);
		SIMTEST_CHECK(Seen && Near.empty(), "a second source of obstacles (the trees) is asked too, and can be taken away");
	}

	SIMTEST_SECTION("A truck drives out of the yard along the ford track");
	{
		SimWorld World;
		VehicleSpec Spec;
		const bool L1 = SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err) && VehicleSpec::LoadFile("Data/Sim/Vehicles/ranger.json", Spec, &Err);
		SIMTEST_CHECK(L1, ("the Ranger loads " + Err).c_str());
		const Json* Start = F.Get("start");
		SIMTEST_CHECK(Start != nullptr, "the map has a start");
		if (L1 && Start)
		{
			TruckSim Sim(Spec, World);
			TruckState T = Sim.NewTruck("ranger", Start->Num("x"), Start->Num("z"), Start->Num("yaw"), G);
			const double Y0 = T.Pos.y;
			bool Finite = true;
			double MaxBelow = -1e9;
			for (int Tick = 0; Tick < 60 * 40; ++Tick)
			{
				T.Master = true;
				T.Starter = !T.Engine.Running && Tick < 240;
				if (Tick > 240) { T.Handbrake = false; T.Gear = 1; T.Range = 1; T.Throttle = 0.5; }
				for (int K = 0; K < 4; ++K) Sim.Step(T, 1.0 / 240, G);
				Finite &= std::isfinite(T.Pos.x + T.Pos.y + T.Pos.z);
				MaxBelow = std::max(MaxBelow, G.Height(T.Pos.x, T.Pos.z) - T.Pos.y);
			}
			const double Moved = std::hypot(T.Pos.x - Start->Num("x"), T.Pos.z - Start->Num("z"));
			std::printf("  40 s: moved %.1f m, from %.1f m to %.1f m high; the ground at most %.2f m over her middle\n", Moved, Y0, T.Pos.y, MaxBelow);
			SIMTEST_CHECK(Finite, "her state stays finite");
			SIMTEST_CHECK(Moved > 20, "she drives off");
			SIMTEST_CHECK(MaxBelow < 0.5, "she stays on the ground, never in it");
		}
	}
	return SimTest::Finish("map_test");
}

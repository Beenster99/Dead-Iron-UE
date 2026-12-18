// The map's trails (motorbikes plan M5, Docs/Trails.md, Tools/map/make_trails.py): the estate's Trails/trails.json
// reads, holds OpenStreetMap's paths and a web of rule-made sheep trails over the open hill (narrow, never on a
// track, mostly off the steep), crossings of burns with their depth, bed and current, and jumps; a built jump is in
// the ground's own heights (a lip over the bank); the ground under a trail is its type (15 path, 16 rocky path);
// and the queries a bike asks (the trail under it, the jump ahead) answer. Run from the repository root.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "Map/EstateGround.h"
#include "Map/Trails.h"
#include "simtest.h"

using namespace DeadIronSim;

int main()
{
	SIMTEST_SECTION("The estate's trails read");
	FTrails T;
	std::string Err;
	const bool Ok = T.Load("Data/Maps/Estate/Trails/trails.json", &Err);
	SIMTEST_CHECK(Ok, ("Trails/trails.json reads " + Err).c_str());
	if (!Ok) return SimTest::Finish("trails_test");
	int Mapped = 0, Sheep = 0;
	for (const FTrails::FTrail& R : T.All())
	{
		Mapped += R.bMapped;
		Sheep += R.Kind == FTrails::EKind::Sheep;
	}
	std::printf("       %d trails (%d mapped, %d sheep), %.0f km; %d crossings, %d jumps\n", int(T.All().size()), Mapped, Sheep,
	            T.TotalLength() / 1000, int(T.Crossings().size()), int(T.Jumps().size()));
	SIMTEST_CHECK(Mapped > 0, "OpenStreetMap's paths are in");
	SIMTEST_CHECK(Sheep > 300 && T.TotalLength() > 150000, "a web of sheep trails over the open hill (hundreds of km on 100 km2)");

	SIMTEST_SECTION("What a trail is like");
	FEstateGround G;
	SIMTEST_CHECK(G.Load("Data/Maps/Estate", &Err), ("the estate's ground loads " + Err).c_str());
	{
		int Narrow = 0, OnTrack = 0, Pts = 0, Typed = 0, Steep = 0, Segs = 0;
		for (const FTrails::FTrail& R : T.All())
		{
			if (R.Kind == FTrails::EKind::Sheep) Narrow += R.Width >= 0.3 && R.Width <= 0.65;
			for (size_t K = 0; K < R.X.size(); ++K)
			{
				++Pts;
				const int C = G.ClassAt(R.X[K], R.Z[K]);
				OnTrack += C == ClassTrack || C == ClassRoad;
				const int Ty = G.TypeAt(R.X[K], R.Z[K]);
				Typed += Ty == 15 || Ty == 16 || Ty == 0 || Ty == 8 || Ty == 13;
				if (K)
				{
					++Segs;
					const double L = std::hypot(R.X[K] - R.X[K - 1], R.Z[K] - R.Z[K - 1]);
					Steep += L > 0.5 && std::fabs(R.Y[K] - R.Y[K - 1]) / L > 0.5;
				}
			}
		}
		SIMTEST_CHECK(Narrow == Sheep, "every sheep trail is a narrow line, 30 to 65 cm");
		SIMTEST_CHECK(OnTrack < Pts / 50, ("trails run off the tracks (" + std::to_string(OnTrack) + " of " + std::to_string(Pts) + " points on one)").c_str());
		SIMTEST_CHECK(Typed > Pts * 0.97, ("the ground under a trail is its type (" + std::to_string(Typed) + " of " + std::to_string(Pts) + ")").c_str());
		SIMTEST_CHECK(Steep < Segs / 50, "trails keep off the steepest ground (the contours)");
	}
	// The trail heights are the ground's.
	{
		const FTrails::FTrail& R = T.All()[T.All().size() / 2];
		const size_t K = R.X.size() / 2;
		SIMTEST_NEAR(R.Y[K], G.Height(R.X[K], R.Z[K]), 0.02, "a trail's heights are the ground's (after the lips are built)");
	}
	// Some of it is rocky (the skill sections the person asked for).
	{
		double Rocky = 0, All = 0;
		for (const FTrails::FTrail& R : T.All())
			for (size_t K = 1; K < R.X.size(); ++K)
			{
				const double L = std::hypot(R.X[K] - R.X[K - 1], R.Z[K] - R.Z[K - 1]);
				All += L;
				if (R.Rocky[K] >= 0.5) Rocky += L;
			}
		SIMTEST_CHECK(Rocky > 0.01 * All && Rocky < 0.4 * All, ("some trails are rocky: " + std::to_string(int(Rocky / 1000)) + " km").c_str());
	}

	SIMTEST_SECTION("Burns");
	{
		int Fords = 0, Bad = 0, WithBed = 0;
		for (const FTrails::FCrossing& C : T.Crossings())
		{
			Fords += C.Kind == FTrails::ECrossing::Ford;
			Bad += !(C.Depth >= 0 && C.Depth < 3 && C.Current > 0 && C.Current <= 3.0 && C.Trail >= 0 && C.Trail < int(T.All().size()));
			WithBed += C.Bed == "stones" || C.Bed == "gravel" || C.Bed == "mud";
		}
		SIMTEST_CHECK(T.Crossings().size() > 100, "trails cross burns often (the person: a rider crosses a lot of burns)");
		SIMTEST_CHECK(Fords > 0 && Bad == 0, "every crossing has its depth, current and trail");
		SIMTEST_CHECK(WithBed == int(T.Crossings().size()), "and its bed");
	}

	SIMTEST_SECTION("Jumps");
	{
		int Built = 0, Natural = 0, Raised = 0;
		for (const FTrails::FJump& J : T.Jumps())
		{
			if (!J.bBuilt)
			{
				++Natural;
				continue;
			}
			++Built;
			// The lip is in the ground: higher than the ground 4 m back along the run-up, by more than the slope.
			const double Dx = std::sin(J.Yaw), Dz = -std::cos(J.Yaw);
			const double AtLip = G.Height(J.X, J.Z), Back = G.Height(J.X - Dx * 4, J.Z - Dz * 4);
			Raised += AtLip - Back > 0.2;
			SIMTEST_CHECK(J.Face >= 12 && J.Speed > 5 && J.Speed < 20 && J.Gap > 1 && J.Lip >= 0.6, "a built jump has its face, gap, lip and take-off speed");
		}
		SIMTEST_CHECK(Built >= 8, ("jumps are built across burns: " + std::to_string(Built)).c_str());
		SIMTEST_CHECK(Raised >= Built * 3 / 4, ("their lips are in the ground's heights (" + std::to_string(Raised) + " of " + std::to_string(Built) + ")").c_str());
		SIMTEST_CHECK(Natural > 20, "natural banks, hags and rock steps are marked");
		int Linked = 0;
		for (const FTrails::FCrossing& C : T.Crossings()) Linked += C.Jump >= 0 && T.Jumps()[size_t(C.Jump)].bBuilt;
		SIMTEST_CHECK(Linked == Built, "each built jump is its crossing's");
	}

	SIMTEST_SECTION("A bike's questions");
	{
		const FTrails::FTrail& R = T.All()[0];
		const size_t K = R.X.size() / 2;
		FTrails::FHit H;
		SIMTEST_CHECK(T.On(R.X[K], R.Z[K], 0.0, &H) && H.Dist < 0.05, "on a trail's line is on it");
		const double Nx = std::cos(H.Yaw), Nz = std::sin(H.Yaw);   // (across the line)
		SIMTEST_CHECK(!T.On(R.X[K] + Nx * 3.0, R.Z[K] + Nz * 3.0) || T.Nearest(R.X[K] + Nx * 3.0, R.Z[K] + Nz * 3.0, 4, H), "3 m off it is off it (unless another trail is there)");
		SIMTEST_CHECK(T.Nearest(R.X[K] + Nx * 3.0, R.Z[K] + Nz * 3.0, 10.0, H) && H.Dist > 0.5, "the nearest trail from beside it");
		int Found = 0, Tried = 0;
		for (const FTrails::FJump& J : T.Jumps())
		{
			if (!J.bBuilt) continue;
			++Tried;
			const double Dx = std::sin(J.Yaw), Dz = -std::cos(J.Yaw);
			const int A = T.JumpAhead(J.X - Dx * 20, J.Z - Dz * 20, J.Yaw, 40);
			Found += A >= 0 && std::hypot(T.Jumps()[size_t(A)].X - J.X, T.Jumps()[size_t(A)].Z - J.Z) < 1;
			SIMTEST_CHECK(T.JumpAhead(J.X - Dx * 20, J.Z - Dz * 20, J.Yaw + 3.14159, 40) != &J - &T.Jumps()[0], "not when riding away from it");
		}
		SIMTEST_CHECK(Found == Tried, "the jump ahead, 20 m out on its run-up");
	}
	return SimTest::Finish("trails_test");
}

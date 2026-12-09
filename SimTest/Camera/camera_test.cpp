// How the player's head moves (Source/DeadIron/Sim/Camera/HeadMotion.h, Docs/Camera.md).
//
// The cab head is driven through braking, a bend and a bump at several frame rates: it must go the way a
// real head goes (forward under braking, outward in a bend, settle when it's steady), by the same amount
// whatever the frames, and never further than the neck lets it. The walk's bob must rise and fall once a
// footfall, fade when standing, and a landing must dip and come back.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "Camera/HeadMotion.h"
#include "Vehicle/Truck.h"
#include "simtest.h"

using namespace DeadIronCamera;

namespace
{
constexpr double Pi = 3.14159265358979323846;

std::vector<double> Frames(int Kind, double Seconds)
{
	std::vector<double> Out;
	uint32_t Seed = 777u + uint32_t(Kind);
	auto Rand = [&Seed]() {
		Seed = Seed * 1664525u + 1013904223u;
		return double(Seed >> 8) / double(1u << 24);
	};
	double T = 0.0;
	while (T < Seconds)
	{
		double Dt = 1.0 / 60.0;
		if (Kind == 1) Dt = 1.0 / 144.0;
		if (Kind == 2) Dt = 1.0 / (70.0 + 30.0 * Rand());
		if (Kind == 3) Dt = 1.0 / 30.0;
		Out.push_back(Dt);
		T += Dt;
	}
	return Out;
}

struct FRun
{
	double MostFore = 0.0, MostBack = 0.0, MostSide = 0.0, EndFore = 0.0, EndSide = 0.0, BrakingFore = 0.0;
	double MostUp = 0.0, MostDown = 0.0;
};

// Straight along x at 15 m/s, braking hard (6 m/s2) from 2 s to a stop, standing; then a bend.
FRun Brake(int Kind)
{
	CabHead Head;
	FRun R;
	double T = 0.0, X = 0.0, V = 15.0;
	const V3 F(1, 0, 0), Rt(0, 1, 0), U(0, 0, 1);
	for (double Dt : Frames(Kind, 6.0))
	{
		T += Dt;
		if (T > 2.0) V = std::max(0.0, V - 6.0 * Dt);
		X += V * Dt;
		Head.Step(V3(X, 0, 1.8), F, Rt, U, Dt);
		R.MostFore = std::max(R.MostFore, Head.Offset().x);
		R.MostBack = std::min(R.MostBack, Head.Offset().x);
		if (T > 3.5 && T < 4.0) R.BrakingFore = Head.Offset().x;
	}
	R.EndFore = Head.Offset().x;
	return R;
}

// Round a bend of 30 m radius at 12 m/s (4.8 m/s2 sideways), turning left (towards -y).
FRun Bend(int Kind)
{
	CabHead Head;
	FRun R;
	double T = 0.0, Ang = 0.0;
	const double Rad = 30.0, V = 12.0;
	for (double Dt : Frames(Kind, 8.0))
	{
		T += Dt;
		Ang += V / Rad * Dt;
		// The circle's centre at (0, -Rad): she drives round it anticlockwise seen from above with +y right,
		// so her left (-y side) is always towards the centre.
		const V3 P(Rad * std::sin(Ang), -Rad + Rad * std::cos(Ang), 1.8);
		const V3 F(std::cos(Ang), -std::sin(Ang), 0.0);
		const V3 Rt(std::sin(Ang), std::cos(Ang), 0.0);
		Head.Step(P, F, Rt, V3(0, 0, 1), Dt);
		if (T > 5.0) R.EndSide = Head.Offset().y;
		R.MostSide = std::max(R.MostSide, std::abs(Head.Offset().y));
	}
	return R;
}

// Over a 10 cm step at 8 m/s: the cab rises 10 cm in 0.05 s and stays up.
FRun Bump(int Kind)
{
	CabHead Head;
	FRun R;
	double T = 0.0;
	for (double Dt : Frames(Kind, 3.0))
	{
		T += Dt;
		const double Z = 1.8 + (T < 1.0 ? 0.0 : T < 1.05 ? 0.1 * (T - 1.0) / 0.05 : 0.1);
		Head.Step(V3(8.0 * T, 0, Z), V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1), Dt);
		R.MostUp = std::max(R.MostUp, Head.Offset().z);
		R.MostDown = std::min(R.MostDown, Head.Offset().z);
	}
	R.EndFore = Head.Offset().z;
	return R;
}
} // namespace

int main()
{
	const HeadTune& Tn = DefaultTune();

	SIMTEST_SECTION("The cab head: braking");
	{
		const FRun A = Brake(0);
		SIMTEST_CHECK(A.BrakingFore > 0.03, "braking hard throws the head forward (over 3 cm)");
		SIMTEST_CHECK(A.MostFore <= Tn.MostFore + 1e-9, "never past the neck's reach forward");
		SIMTEST_CHECK(A.MostBack < -0.005, "it rocks back as she stops");
		SIMTEST_NEAR(A.EndFore, 0.0, 0.002, "and settles once she stands");
		for (int K = 1; K < 4; K++)
		{
			const FRun B = Brake(K);
			SIMTEST_NEAR(B.BrakingFore, A.BrakingFore, 0.004, "the same lean under braking at 144, uneven and 30 fps");
			SIMTEST_NEAR(B.MostBack, A.MostBack, 0.004, "the same rock back at every frame rate");
		}
	}

	SIMTEST_SECTION("The cab head: a bend");
	{
		const FRun A = Bend(0);
		SIMTEST_CHECK(A.EndSide > 0.02, "turning left leans the head out to the right");
		SIMTEST_CHECK(A.MostSide <= Tn.MostSide + 1e-9, "never past the neck's reach sideways");
		for (int K = 1; K < 4; K++) SIMTEST_NEAR(Bend(K).EndSide, A.EndSide, 0.003, "the same lean at every frame rate");
		CabHead H;
		H.Step(V3(0, 0, 0), V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1), 1.0 / 60.0);
		H.Step(V3(0, 0.02, 0), V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1), 1.0 / 60.0);
		SIMTEST_CHECK(H.Offset().y < 0.0 && H.LeanDeg() < 0.0, "a jolt to the right leaves the head (and its roll) behind, to the left");
	}

	SIMTEST_SECTION("The cab head: a bump");
	{
		const FRun A = Bump(0);
		SIMTEST_CHECK(A.MostDown < -0.01, "the cab rising leaves the head low for a moment");
		SIMTEST_CHECK(A.MostDown >= -Tn.MostUp - 1e-9, "never past the neck's reach up or down");
		SIMTEST_NEAR(A.EndFore, 0.0, 0.003, "and it settles on the new height");
		for (int K = 1; K < 4; K++) SIMTEST_NEAR(Bump(K).MostDown, A.MostDown, 0.006, "the same at every frame rate");
	}

	SIMTEST_SECTION("The cab head: teleports and hitches");
	{
		CabHead H;
		const V3 F(1, 0, 0), R(0, 1, 0), U(0, 0, 1);
		H.Step(V3(0, 0, 0), F, R, U, 1.0 / 60.0);
		H.Step(V3(500, 0, 0), F, R, U, 1.0 / 60.0);
		SIMTEST_NEAR(H.Offset().Length(), 0.0, 1e-9, "a truck righted or fetched far away takes the head with it");
		H.Step(V3(500.1, 0, 0), F, R, U, 2.0);
		SIMTEST_NEAR(H.Offset().Length(), 0.0, 1e-9, "a two second hitch starts it afresh rather than flinging it");
		H.Step(V3(500.1, 0, 0), F, R, U, 0.0);
		SIMTEST_CHECK(std::isfinite(H.Offset().x), "a frame of no time leaves it be");
	}

	SIMTEST_SECTION("Walking");
	{
		WalkBob B;
		double Lo = 1e9, Hi = -1e9;
		int Falls = 0;
		double Last = B.GetPhase();
		for (int i = 0; i < 600; i++)   // 10 s at the walk
		{
			B.Step(4.5, true, 1.0 / 60.0);
			if (i > 300)
			{
				Lo = std::min(Lo, B.Offset().z);
				Hi = std::max(Hi, B.Offset().z);
				if (std::fmod(B.GetPhase(), Pi) < std::fmod(Last, Pi)) Falls++;
			}
			Last = B.GetPhase();
		}
		SIMTEST_NEAR(Hi - Lo, Tn.WalkBob, 0.002, "the eyes rise and fall by the walk's bob");
		SIMTEST_CHECK(Falls >= 9 && Falls <= 11, "about two footfalls a second at the walk (5 s counted)");
		SIMTEST_CHECK(std::abs(B.RollDeg()) <= Tn.RollDeg + 1e-9, "the roll stays small");
		for (int i = 0; i < 120; i++) B.Step(0.0, true, 1.0 / 60.0);
		SIMTEST_NEAR(B.Offset().z, 0.0, 0.001, "standing still, the bob has faded away");
		SIMTEST_NEAR(B.FovAdd(), 0.0, 1e-6, "and no wider view standing");
		for (int i = 0; i < 300; i++) B.Step(7.0, true, 1.0 / 60.0);
		SIMTEST_NEAR(B.FovAdd(), Tn.RunFov, 0.05, "a run widens the view a little");
		for (int i = 0; i < 300; i++) B.Step(7.0, false, 1.0 / 60.0);
		SIMTEST_NEAR(B.GetAmount(), 0.0, 0.001, "in the air there is no bob");

		WalkBob L;
		L.Land(3.0);
		double Deepest = 0.0;
		for (int i = 0; i < 240; i++)
		{
			L.Step(0.0, true, 1.0 / 60.0);
			Deepest = std::min(Deepest, L.GetDip());
		}
		SIMTEST_CHECK(Deepest < -0.02 && Deepest > -0.06, "landing from a jump dips the eyes 2 to 6 cm");
		SIMTEST_NEAR(L.GetDip(), 0.0, 0.002, "and they come back up");
		WalkBob Kerb;
		Kerb.Land(0.4);
		SIMTEST_NEAR(Kerb.GetDip(), 0.0, 1e-12, "a step off a kerb has no dip");

		WalkBob C;
		C.Crouched(-0.3);
		C.Step(0.0, true, 1.0 / 60.0);
		SIMTEST_CHECK(C.Offset().z > 0.2, "crouching, the eyes start where they were rather than jumping down");
		for (int i = 0; i < 60; i++) C.Step(0.0, true, 1.0 / 60.0);
		SIMTEST_NEAR(C.Offset().z, 0.0, 0.001, "and are down within a second");
	}

	SIMTEST_SECTION("Behind the truck");
	{
		ChaseFeel C;
		for (int i = 0; i < 600; i++) C.Step(25.0, 1.0 / 60.0);
		SIMTEST_NEAR(C.FovAdd(), Tn.ChaseFovAtSpeed, 0.01, "at speed the view widens");
		SIMTEST_NEAR(C.ReachScale(), 1.0 + Tn.ChaseReachAtSpeed, 0.001, "and the camera drops back");
		ChaseFeel D;
		for (int i = 0; i < 100; i++) D.Step(25.0, 1.0 / 30.0);
		ChaseFeel E;
		for (int i = 0; i < 400; i++) E.Step(25.0, 1.0 / 120.0);
		SIMTEST_NEAR(D.Share, E.Share, 1e-9, "the same after 3.33 s at 30 and 120 fps");
	}

	SIMTEST_SECTION("The shakes");
	{
		const double Idle = EngineShake(650, 650, 2800, 6, false, true, false);
		const double Mid = EngineShake(1600, 650, 2800, 6, false, true, false);
		const double Top = EngineShake(2800, 650, 2800, 6, false, true, false);
		SIMTEST_CHECK(Idle > Mid, "a diesel shakes the cab more at idle than at cruising revs");
		SIMTEST_CHECK(Top > Mid, "and a little more again near the top");
		SIMTEST_CHECK(EngineShake(650, 650, 2800, 4, false, true, false) > Idle, "a four shakes more than a six");
		SIMTEST_CHECK(EngineShake(800, 800, 4500, 6, true, true, false) < Idle, "a petrol less than a diesel");
		SIMTEST_CHECK(EngineShake(0, 650, 2800, 6, false, false, false) == 0.0, "nothing when she's stopped");
		SIMTEST_CHECK(EngineShake(150, 650, 2800, 6, false, false, true) > 0.3, "the starter turning her shakes the cab");
		SIMTEST_CHECK(EngineShake(400, 650, 2800, 3, false, true, false) <= 1.0, "never past full");

		RoadBuzz R;
		R.Step(1.0, 0.1);
		SIMTEST_CHECK(R.Level > 0.5, "rough ground comes in quickly");
		const double Was = R.Level;
		R.Step(0.0, 0.1);
		SIMTEST_CHECK(R.Level > 0.4 * Was, "and dies away more slowly");

		using namespace DeadIronSim;
		SIMTEST_CHECK(EventJolt(EvClunk) > 0.0 && EventJolt(EvKnock) > 0.0 && EventJolt(EvWinchSlip) > 0.0, "the truck's clunk, knock and slipping winch jolt the view (bits still match Truck.h)");
		SIMTEST_CHECK(EventJolt(EvStart) > 0.0 && EventJolt(EvStall) > 0.0 && EventJolt(EvDriveClunk) > 0.0 && EventJolt(EvJumpOut) > 0.0, "and so do a start, a stall, a drive clunk and jumping out of gear");
		SIMTEST_CHECK(EventJolt(EvClick) == 0.0 && EventJolt(EvOverheat) == 0.0, "a click or boiling doesn't");
	}

	return SimTest::Finish("camera_test");
}

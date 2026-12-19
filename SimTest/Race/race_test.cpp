// Point to point races (Source/DeadIron/Sim/Race, Docs/Race.md; motorbikes plan M7):
//   1. A design: its straight distance through the points and its climb over the ground; its key.
//   2. A race with two riders on made-up routes: the countdown, the points passed in order (a short cut past a
//      point doesn't count), the finish, places, crashes and stuck marks on the track, the awards.
//   3. The replay: a route's place between samples, the route growing to a time.
//   4. Best times: a faster run replaces a slower one, a slower one doesn't; written and read back (the ghost).
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "simtest.h"
#include "Race/Race.h"
#include "Vehicle/Ground.h"

using namespace DeadIronRace;

namespace
{
char Buf[512];
const char* Say(const char* Fmt, ...) __attribute__((format(printf, 1, 2)));
const char* Say(const char* Fmt, ...)
{
	va_list A;
	va_start(A, Fmt);
	std::vsnprintf(Buf, sizeof Buf, Fmt, A);
	va_end(A);
	return Buf;
}
// A hill: up 1 m in 10 along +x to x 500, then flat.
struct Hill : DeadIronSim::ITerrain
{
	double Height(double X, double) const override { return std::clamp(X, 0.0, 500.0) * 0.1; }
	double Softness(double, double) const override { return 0.2; }
	int Surface(double, double) const override { return 3; }
};
} // namespace

int main()
{
	SIMTEST_SECTION("A design");
	Design D;
	SIMTEST_CHECK(!D.Ready() && D.StraightM() == 0, "not ready without a start and a finish");
	D.bStart = D.bFinish = true;
	D.Start = {0, 0, 25};
	D.Via = {{400, 0, 25}};
	D.Finish = {400, 300, 25};
	SIMTEST_NEAR(D.StraightM(), 700.0, 0.5, "straight distance through the point: 400 + 300 m");
	Hill H;
	SIMTEST_NEAR(D.ClimbM(H), 40.0, 0.5, "climbs 40 m on the way (up the hill to x 400)");
	Design D2 = D;
	D2.Start.X += 4;
	SIMTEST_CHECK(D.Key() == D2.Key(), Say("the same pair keys the same within a few metres (%s)", D.Key().c_str()));

	SIMTEST_SECTION("Two riders");
	Race R;
	R.D = D;
	SIMTEST_CHECK(R.Begin({"Ann", "Bob"}, {0, 1}), "begun");
	SIMTEST_CHECK(R.At == Phase::Countdown && R.Clock < 0, "counting down");
	// Ann: along x to the point at 10 m/s, then up z to the finish; a jump on the way (both wheels off 1.2 s), a
	// wheelie (front up 2 s), one crash. Bob: straight for the finish (skips the point), then stuck, then back to it.
	const double Dt = 0.1;
	double Ax = 0, Az = 0, Bx = 0, Bz = 0;
	int BobLeg = 0;
	for (int I = 0; I < 20000 && !R.Over(); ++I)
	{
		Feel A, B;
		if (R.At == Phase::Running)
		{
			if (Ax < 400) Ax += 1.0;
			else Az += 1.0;
			const double Tn = R.Clock;
			A.bFront = !(Tn > 10 && Tn < 12) && !(Tn > 20 && Tn < 21.2);
			A.bRear = !(Tn > 20 && Tn < 21.2);
			A.bCrashed = Tn > 30 && Tn < 33;
			if (BobLeg == 0)
			{
				Bx += 0.6;
				Bz += 0.45;
				if (Bx >= 400) BobLeg = 1;
			}
			else if (BobLeg == 1 && Tn > 120) BobLeg = 2;
			else if (BobLeg == 2)
			{
				Bz -= 0.8;
				if (Bz <= 0) BobLeg = 3;
			}
			else if (BobLeg == 3) Bz += 0.8;
		}
		A.X = Ax;
		A.Z = Az;
		A.Speed = R.At == Phase::Running ? 10.0 : 0.0;
		B.X = Bx;
		B.Z = Bz;
		B.Speed = BobLeg == 1 ? 0.0 : 7.5;
		R.Step(Dt, {A, B});
	}
	SIMTEST_CHECK(R.Over(), Say("over (%.0f s)", R.Clock));
	const Rider &Ann = R.Riders[0], &Bob = R.Riders[1];
	SIMTEST_CHECK(Ann.bFinished && std::fabs(Ann.FinishT - 68.0) < 2.0, Say("Ann finished in ~68 s (%.1f)", Ann.FinishT));
	SIMTEST_CHECK(Bob.bFinished && Bob.FinishT > Ann.FinishT, Say("Bob finished later: his short cut past the point didn't count (%.1f s)", Bob.FinishT));
	const std::vector<Result> Rs = R.Results();
	SIMTEST_CHECK(Rs[0].Rider == 0 && Rs[0].Place == 1 && Rs[1].Place == 2, "Ann 1st, Bob 2nd");
	SIMTEST_CHECK(Ann.Crashes == 1, Say("Ann's crash counted (%d)", Ann.Crashes));
	bool bCrashMark = false, bStuckMark = false;
	for (const Sample& S : Ann.Track) bCrashMark = bCrashMark || (S.Flags & FlagCrash);
	for (const Sample& S : Bob.Track) bStuckMark = bStuckMark || (S.Flags & FlagStuck);
	SIMTEST_CHECK(bCrashMark && bStuckMark, "a crash mark on Ann's track, a stuck mark on Bob's");
	SIMTEST_CHECK(Ann.Track.size() > 100 && Ann.Track.size() < 200, Say("a small track: twice a second (%d samples)", int(Ann.Track.size())));
	SIMTEST_NEAR(Ann.BestAir, 1.2, 0.15, "Ann's jump: 1.2 s in the air");
	SIMTEST_NEAR(Ann.BestWheelie, 2.0, 0.15, "Ann's wheelie: 2 s");
	const std::vector<Award> Aw = R.Awards();
	bool bFast = false, bJump = false, bCrash = false;
	for (const Award& A : Aw)
	{
		std::printf("      %s: %s (%s)\n", A.Title.c_str(), R.Riders[size_t(A.Rider)].Name.c_str(), A.What.c_str());
		bFast = bFast || (A.Title == "Fastest" && A.Rider == 0);
		bJump = bJump || (A.Title == "Biggest jump" && A.Rider == 0);
		bCrash = bCrash || (A.Title == "Most crashes" && A.Rider == 0);
	}
	SIMTEST_CHECK(bFast && bJump && bCrash, "awards: fastest, biggest jump and most crashes to Ann");

	SIMTEST_SECTION("The replay");
	double X = 0, Z = 0;
	const bool bAt = PlaceAt(Ann.Track, 20.25, X, Z);
	SIMTEST_CHECK(bAt && std::fabs(X - 202.5) < 3.0, Say("Ann's place between samples (x %.1f at 20.25 s)", X));
	const std::vector<Sample> Half = TrackTo(Ann.Track, 30.0);
	SIMTEST_CHECK(!Half.empty() && std::fabs(Half.back().T - 30.0) < 0.01 && Half.size() < Ann.Track.size(), Say("the route grows to a time (%d samples to 30 s)", int(Half.size())));

	SIMTEST_SECTION("Best times and the ghost");
	Bests B;
	SIMTEST_CHECK(B.Offer(R) && B.Of(D.Key()) && B.Of(D.Key())->Name == "Ann", "the first race's best is kept");
	Race Slow = R;
	Slow.Riders[0].FinishT += 10;
	SIMTEST_CHECK(!B.Offer(Slow), "a slower one isn't");
	Race Fast = R;
	Fast.Riders[0].FinishT -= 5;
	SIMTEST_CHECK(B.Offer(Fast) && std::fabs(B.Of(D.Key())->Time - (Ann.FinishT - 5)) < 1e-6, "a faster one is");
	Bests Back;
	Back.Read(B.Write());
	const Best* G = Back.Of(D.Key());
	SIMTEST_CHECK(G && G->Name == "Ann" && G->Track.size() == Ann.Track.size() && std::fabs(G->Time - B.Of(D.Key())->Time) < 0.01, "written and read back, route and all");
	SIMTEST_CHECK(G && PlaceAt(G->Track, 20.25, X, Z) && std::fabs(X - 202.5) < 3.0, "the ghost rides the same route");
	return SimTest::Finish("race_test");
}

// Smooth driving on screen (Source/DeadIron/Sim/Smooth/Smooth.h, Docs/Smooth.md).
//
// A truck going steadily at 25 m/s (90 km/h), stepped at the sim's 60 Hz and drawn at 80-90 fps with
// uneven frames (as 0.7.1 ran on the person's PC) and with hitches: her drawn place must move by exactly
// what each frame's time asks, and the chase camera must hold her still in its view. The old chase
// camera (Unreal's spring arm lag, worked out before she was moved each frame) is run too, to show the
// judder this check catches.
#include <cstdio>
#include <cstdint>
#include <vector>

#include "Smooth/Smooth.h"
#include "simtest.h"

using DeadIronSmooth::V3;

namespace
{
constexpr double TickDt = 1.0 / 60.0;
constexpr int MostTicks = 8;
constexpr double LagRate = 8.0;   // the chase camera's (ADITruck: CameraLagSpeed 8)
const V3 Velocity(25.0, 0.0, 0.0);

// Frame lengths: Kind 0 steady 85 fps; 1 uneven 80-90 fps; 2 uneven with a hitch now and then; 3 a 144 Hz
// screen; 4 a 50 fps machine.
std::vector<double> Frames(int Kind, int N)
{
	std::vector<double> Out;
	uint32_t Seed = 12345u + uint32_t(Kind);
	auto Rand = [&Seed]() {
		Seed = Seed * 1664525u + 1013904223u;
		return double(Seed >> 8) / double(1u << 24);
	};
	for (int i = 0; i < N; i++)
	{
		double Dt = 1.0 / 85.0;
		if (Kind == 1) Dt = 1.0 / (80.0 + 10.0 * Rand());
		if (Kind == 2) Dt = (i % 97 == 50) ? 0.040 : 1.0 / (75.0 + 20.0 * Rand());
		if (Kind == 3) Dt = 1.0 / 144.0 * (0.95 + 0.1 * Rand());
		if (Kind == 4) Dt = 1.0 / 50.0 * (0.9 + 0.2 * Rand());
		Out.push_back(Dt);
	}
	return Out;
}

struct Run
{
	DeadIronSmooth::Judgement Now, Old;
};

// The game's frame: the sim ticks, she is drawn between her last two ticks, the camera follows.
Run Drive(const std::vector<double>& Dts)
{
	DeadIronSmooth::TickClock Clock;
	DeadIronSmooth::ChaseLag Lag;
	V3 Prev, Cur;   // her last two ticks
	double SimTime = 0.0;
	V3 Drawn, OldLag;
	bool bOld = false;
	std::vector<DeadIronSmooth::Frame> NowFrames, OldFrames;
	for (double Dt : Dts)
	{
		// Now: stepped, drawn, then the camera (ADITruck::ShowHost, then FollowChase, before the arm ticks).
		const int N = Clock.Advance(Dt, TickDt, MostTicks);
		for (int k = 0; k < N; k++)
		{
			Prev = Cur;
			SimTime += TickDt;
			Cur = Velocity * SimTime;
		}
		const V3 Before = Drawn;
		const double A = Clock.Alpha(TickDt);
		Drawn = Prev + (Cur - Prev) * A;
		const V3 Cam = Lag.Step(Drawn, Dt, LagRate, 50.0);
		// (The game's world delta is the clamped one the clock took.)
		const double WorldDt = Dt < 0.25 ? Dt : 0.25;
		NowFrames.push_back({WorldDt, Drawn, Drawn - Cam});

		// Old: the spring arm lagged toward where she was drawn last frame (it ticked before she moved),
		// and was then carried along with her by this frame's move.
		if (!bOld)
		{
			OldLag = Before;
			bOld = true;
		}
		OldLag = DeadIronSmooth::VInterpTo(OldLag, Before, Dt, LagRate);
		const V3 OldCam = OldLag + (Drawn - Before);
		OldFrames.push_back({WorldDt, Drawn, Drawn - OldCam});
	}
	// The first two seconds settle (she and the camera were standing at the start).
	const size_t Skip = 2 * 90;
	std::vector<DeadIronSmooth::Frame> NowTail(NowFrames.begin() + long(Skip), NowFrames.end());
	std::vector<DeadIronSmooth::Frame> OldTail(OldFrames.begin() + long(Skip), OldFrames.end());
	return {DeadIronSmooth::Judge(NowTail, Velocity), DeadIronSmooth::Judge(OldTail, Velocity)};
}

void Say(const char* Name, const DeadIronSmooth::Judgement& J)
{
	std::printf("    %-22s %d frames %.1f-%.1f ms: her step off by %.3f mm at worst; in the camera's view she moved %.2f mm at worst, %.2f mm rms\n", Name, J.Frames,
		J.DtMin * 1000.0, J.DtMax * 1000.0, J.StepErrMax * 1000.0, J.ViewJumpMax * 1000.0, J.ViewJumpRms * 1000.0);
}
} // namespace

int main()
{
	SIMTEST_SECTION("The fixed tick drawn between its steps");
	{
		DeadIronSmooth::TickClock C;
		SIMTEST_CHECK(C.Advance(1.0 / 85.0, TickDt, MostTicks) == 0, "a short first frame steps nothing");
		SIMTEST_CHECK(C.Advance(1.0 / 85.0, TickDt, MostTicks) == 1, "the next one steps once");
		SIMTEST_CHECK(C.Alpha(TickDt) > 0.0 && C.Alpha(TickDt) < 1.0, "drawn part way to the next tick");
		DeadIronSmooth::TickClock H;
		SIMTEST_CHECK(H.Advance(2.0, TickDt, MostTicks) == MostTicks, "a hitch steps at most 8 ticks");
		SIMTEST_CHECK(H.Alpha(TickDt) <= 1.0, "and lets the rest go");
	}

	const char* Names[] = {"steady 85 fps", "uneven 80-90 fps", "uneven with hitches", "144 Hz", "50 fps"};
	for (int Kind = 0; Kind < 5; Kind++)
	{
		std::printf("%s\n", Names[Kind]);
		const Run R = Drive(Frames(Kind, 90 * 12));
		Say("now", R.Now);
		Say("old spring arm lag", R.Old);
		char What[160];
		std::snprintf(What, sizeof What, "%s: her drawn move is the frame's time at 25 m/s (within 0.1 mm)", Names[Kind]);
		SIMTEST_CHECK(R.Now.StepErrMax < 1e-4, What);
		std::snprintf(What, sizeof What, "%s: the chase camera holds her still in its view (within 1 mm a frame)", Names[Kind]);
		SIMTEST_CHECK(R.Now.ViewJumpMax < 1e-3, What);
		if (Kind == 1 || Kind == 2)
		{
			std::snprintf(What, sizeof What, "%s: the old spring arm lag shook her in its view (over 5 mm a frame: what this check catches)", Names[Kind]);
			SIMTEST_CHECK(R.Old.ViewJumpMax > 5e-3, What);
		}
	}

	SIMTEST_SECTION("The chase camera's lag");
	{
		DeadIronSmooth::ChaseLag L;
		const V3 A = L.Step(V3(0, 0, 0), 0.01, LagRate, 50.0);
		SIMTEST_NEAR(A.x, 0.0, 1e-12, "starts on her");
		const V3 B = L.Step(V3(100, 0, 0), 0.01, LagRate, 50.0);
		SIMTEST_NEAR(B.x, 100.0, 1e-12, "a jump over the snap distance goes straight there");
		// Going steadily, it trails by Speed/Rate.
		V3 C;
		for (int i = 1; i <= 2000; i++) C = L.Step(V3(100.0 + 25.0 * i * 0.01, 0, 0), 0.01, LagRate, 50.0);
		SIMTEST_NEAR(100.0 + 25.0 * 20.0 - C.x, 25.0 / LagRate, 1e-6, "trails her by speed / rate");
		// Stopped, it catches up.
		for (int i = 0; i < 500; i++) C = L.Step(V3(600, 0, 0), 0.01, LagRate, 50.0);
		SIMTEST_NEAR(C.x, 600.0, 1e-6, "catches her up when she stops");
	}
	return SimTest::Finish("smooth_test");
}

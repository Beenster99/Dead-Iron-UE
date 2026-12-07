// V3 engine sound, M4b (Sim/V3/EngineBed, Docs/V3.md): the pilot's loops from the real Data/V3/audio.json and
// Data/Sounds/V3, how they share the revs, and the two things that keep a held note from sounding like a loop.
#include "simtest.h"

#include "TruckSound/Pieces.h"
#include "V3/EngineBed.h"
#include "Vehicle/SimJson.h"

#include <cmath>
#include <string>
#include <vector>

using namespace DeadIronSim;
using namespace DeadIronV3;

int main()
{
	std::string Err;
	SIMTEST_SECTION("The pilot's loops from the real Data/V3/audio.json");
	Json J;
	SIMTEST_CHECK(Json::ParseFile("Data/V3/audio.json", J, &Err), ("Data/V3/audio.json reads " + Err).c_str());
	std::vector<std::string> Errors;
	const Bed B = ReadBed(J, &Errors);
	SIMTEST_CHECK(Errors.empty() && B.Valid(), "it reads with no errors");
	SIMTEST_CHECK(B.Loops.size() == 3, "three loops: idle, mid, high");
	for (const BedLoop& L : B.Loops)
	{
		std::vector<float> S;
		double Rate = 0;
		const bool bRead = ReadWav16("Data/Sounds/V3/" + L.Name + ".wav", S, Rate);
		SIMTEST_CHECK(bRead, ("its recording is there: " + L.Name).c_str());
		SIMTEST_CHECK(Rate == 48000.0, ("48 kHz: " + L.Name).c_str());
		SIMTEST_CHECK(bRead && std::fabs(S.size() / Rate - L.Seconds) < 0.05, ("its length is the one written: " + L.Name).c_str());
		SIMTEST_CHECK(!L.bTwoHeads || L.Seconds >= 2.0, ("a two-headed loop is long enough to split: " + L.Name).c_str());
	}
	// The Surveyor idles at 560 and governs at 2,400: the loops lie inside the rate range either side.
	SIMTEST_CHECK(560.0 / B.Loops.front().Rpm >= 0.6, "its idle at 560 rpm plays the idle loop no slower than 0.6x");
	SIMTEST_CHECK(2400.0 / B.Loops.back().Rpm <= 1.5, "its governed 2,400 rpm plays the high loop no faster than 1.5x");

	SIMTEST_SECTION("M5: she catches, is shut off, stalls: one-shots from the recordings");
	for (const std::string* N : {&B.Catch, &B.Stop, &B.Stall})
	{
		std::vector<float> S;
		double Rate = 0;
		SIMTEST_CHECK(!N->empty() && ReadWav16("Data/Sounds/V3/" + *N + ".wav", S, Rate) && Rate == 48000.0 && !S.empty(), ("its recording is there: " + *N).c_str());
		if (N == &B.Catch) SIMTEST_CHECK(std::fabs(S.size() / Rate - B.CatchSeconds) < 0.05, "the catch's length is the one written");
	}
	SIMTEST_CHECK(CatchShare(B, 0) == 0 && CatchShare(B, B.CatchSeconds * 0.4) == 0, "at the catch the loops are silent: her first firings are the recording's");
	SIMTEST_CHECK(CatchShare(B, B.CatchSeconds * 0.75) > 0.2 && CatchShare(B, B.CatchSeconds * 0.75) < 0.8, "then come up under its tail");
	SIMTEST_CHECK(CatchShare(B, B.CatchSeconds) == 1 && CatchShare(B, 99) == 1, "and are all there by its end");
	{
		Bed NoShots = B;
		NoShots.Catch.clear();
		SIMTEST_CHECK(CatchShare(NoShots, 0) == 1, "with no catch recording the loops play at once (the usual engine's way)");
	}

	SIMTEST_SECTION("The revs shared between loops at equal power");
	std::vector<double> W;
	for (double Rpm = 400; Rpm <= 2600; Rpm += 7)
	{
		Weights(B, Rpm, W);
		double P = 0;
		int On = 0;
		for (double w : W)
		{
			P += w * w;
			On += w > 1e-9;
		}
		if (std::fabs(P - 1.0) > 1e-9 || On > 2)
		{
			SIMTEST_CHECK(false, ("equal power, at most two loops, at every speed: fails at " + std::to_string(Rpm)).c_str());
			break;
		}
	}
	Weights(B, 780, W);
	SIMTEST_CHECK(W[0] == 1.0, "at 780 rpm only the idle loop");
	Weights(B, 1230, W);
	SIMTEST_CHECK(std::fabs(W[1] - 1.0) < 1e-9, "at 1,230 rpm only the mid loop");
	Weights(B, 2400, W);
	SIMTEST_CHECK(W[2] == 1.0, "at 2,400 rpm only the high loop");
	Weights(B, 1000, W);
	SIMTEST_CHECK(W[0] > 0 && W[1] > 0 && W[2] == 0, "at 1,000 rpm idle and mid together");
	SIMTEST_CHECK(std::fabs(RateOf(B.Loops[0], 560) - 560.0 / 780.0) < 1e-9, "each loop plays at the engine's revs over its own");
	SIMTEST_CHECK(RateOf(B.Loops[0], 0) == 0.25 && RateOf(B.Loops[2], 9000) == 1.6, "rates are clamped");

	SIMTEST_SECTION("Two heads: a slow random crossfade at constant loudness");
	{
		Rand R(7);
		HeadMix H;
		double Lo = 1, Hi = 0, MaxStep = 0, Prev = H.X;
		int Turns = 0;
		double LastDir = 0;
		bool bFlat = true;
		for (int i = 0; i < 60 * 60; i++)  // a minute at 60 fps
		{
			H.Step(B, 1.0 / 60, R);
			Lo = std::min(Lo, H.X), Hi = std::max(Hi, H.X);
			MaxStep = std::max(MaxStep, std::fabs(H.X - Prev));
			const double Dir = H.X - Prev;
			if (Dir * LastDir < 0 && std::fabs(Dir) > 1e-4) Turns++;
			if (std::fabs(Dir) > 1e-4) LastDir = Dir;
			Prev = H.X;
			bFlat = bFlat && std::fabs(H.GainA() * H.GainA() + H.GainB() * H.GainB() - 1.0) < 1e-9;
		}
		SIMTEST_CHECK(bFlat, "the two heads always add to the same power");
		SIMTEST_CHECK(Lo >= 0.15 - 1e-9 && Hi <= 0.85 + 1e-9, "neither head is ever heard alone (its seam bare)");
		SIMTEST_CHECK(Hi - Lo > 0.3, "the mix really moves over a minute");
		SIMTEST_CHECK(MaxStep < 0.02, "and slides, never jumps (under 2 % a frame)");
		SIMTEST_CHECK(Turns >= 6 && Turns <= 30, ("it changes direction now and then, not every frame: " + std::to_string(Turns)).c_str());
	}

	SIMTEST_SECTION("The governor's wander, only at speed");
	{
		Rand R(11);
		Wander G;
		double MaxHi = 0;
		bool bIdleSteady = true;
		for (int i = 0; i < 60 * 30; i++)
		{
			G.Step(B, 2000, 1.0 / 60, R);
			MaxHi = std::max(MaxHi, std::fabs(G.Factor(B, 2000) - 1.0));
			bIdleSteady = bIdleSteady && G.Factor(B, 780) == 1.0 && G.Factor(B, 1300) == 1.0;
		}
		SIMTEST_CHECK(bIdleSteady, "at idle and up to 1,300 rpm the pitch is the engine's own (a healthy idle is steady)");
		SIMTEST_CHECK(MaxHi > 0.001 && MaxHi <= B.WanderDepth + 1e-12, "above it the pitch drifts, by no more than its depth (0.4 %)");
	}

	SIMTEST_SECTION("A bad audio.json reads as no bed (the truck keeps the usual engine)");
	{
		const char* Bad[] = {
			R"({})",
			R"({"loops":[{"rpm":700}]})",
			R"({"loops":[{"name":"a","rpm":900},{"name":"b","rpm":800}]})",
			R"({"loops":[{"name":"a","rpm":900,"two_heads":true}]})",
		};
		for (const char* S : Bad)
		{
			Json X;
			Json::Parse(S, X, &Err);
			std::vector<std::string> E;
			SIMTEST_CHECK(!ReadBed(X, &E).Valid() && !E.empty(), (std::string("refused with a reason: ") + S).c_str());
		}
	}
	return SimTest::Finish("v3_audio_test");
}

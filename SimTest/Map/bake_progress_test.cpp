// The map baker's progress (Sim/Map/BakeProgress, Docs/MapBaker.md "Baking"): bake.py's lines read into the
// whole bake's bar and one bar per stage, bars that never go back, and the bake screen's fixed layout (no
// two rows on top of each other, everything inside the panel, the same layout from start to end).
//
//   bake_progress_test [<a bake's output>]
//
// Given a real bake's output (CI's Map baker job saves test_bake.py's), it also plays that through line by
// line: the bars must move, never go back, reach every stage, and end full.
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "Map/BakeProgress.h"
#include "simtest.h"

using namespace DeadIronSim;

namespace
{
// The bars' fill, the overall first: what the screen draws.
std::vector<float> Fills(const FBakeProgress& P)
{
	std::vector<float> F{P.Overall()};
	for (const FBakeStage& S : P.Stages()) F.push_back(S.Frac);
	return F;
}

void Play(const std::vector<std::string>& Lines, const char* What)
{
	FBakeProgress P;
	std::vector<float> Was;
	bool Back = false, Moved = false, Stable = true;
	int Read = 0, MaxStep = 0;
	std::vector<BakeScreen::FBox> Shape;
	for (const std::string& L : Lines)
	{
		if (!P.Line(L)) continue;
		++Read;
		const std::vector<float> Now = Fills(P);
		if (Was.size() == Now.size())
			for (size_t I = 0; I < Now.size(); ++I)
			{
				if (Now[I] < Was[I] - 1e-4f) Back = true;
				if (Now[I] > Was[I] + 1e-4f) Moved = true;
			}
		else if (!Was.empty())
			Stable = false;	// the number of bars changed mid-bake: the screen would be remade
		Was = Now;
		MaxStep = P.Step > MaxStep ? P.Step : MaxStep;
		const std::vector<BakeScreen::FBox> B = BakeScreen::Layout((int)P.Stages().size());
		if (!Shape.empty() && B.size() != Shape.size()) Stable = false;
		Shape = B;
	}
	const std::string W(What);
	SIMTEST_CHECK(Read > 3, (W + ": the baker's lines were read").c_str());
	SIMTEST_CHECK(!P.StepNames.empty(), (W + ": the stages were named at the start (BAKE STEPS)").c_str());
	SIMTEST_CHECK(Moved, (W + ": the bars moved").c_str());
	SIMTEST_CHECK(!Back, (W + ": no bar ever went back").c_str());
	SIMTEST_CHECK(Stable, (W + ": the same bars from the first line to the last (nothing remade mid-bake)").c_str());
	SIMTEST_CHECK(P.bDone && !P.bFailed, (W + ": it ended done").c_str());
	SIMTEST_CHECK(MaxStep == P.Steps && P.Steps > 0, (W + ": every stage was reached").c_str());
	bool Full = P.Overall() == 1.f;
	for (const FBakeStage& S : P.Stages()) Full = Full && S.Frac == 1.f && S.State == FBakeStage::EState::Done;
	SIMTEST_CHECK(Full, (W + ": every bar full at the end").c_str());
	SIMTEST_CHECK(PercentText(P.Percent, P.bDone) == "100%", (W + ": 100% at the end").c_str());
	SIMTEST_CHECK(BakeScreen::Check(BakeScreen::Layout((int)P.Stages().size())).empty(), (W + ": its layout is clean").c_str());
}
}

int main(int Argc, char** Argv)
{
	SIMTEST_SECTION("Reading bake.py's lines");
	{
		FBakeProgress P;
		SIMTEST_CHECK(!P.Line("map baker: PASS"), "a line not the baker's is left alone");
		SIMTEST_CHECK(P.Line("BAKE STEPS Finding the place|OpenStreetMap|Heights"), "the stages' names");
		SIMTEST_CHECK(P.StepNames.size() == 3 && P.StepNames[2] == "Heights" && P.Steps == 3, "three stages, named");
		std::vector<FBakeStage> S = P.Stages();
		SIMTEST_CHECK(S.size() == 3 && S[0].Frac == 0.f && S[0].State == FBakeStage::EState::ToCome, "before the first line: three empty bars");
		P.Line("BAKE 34.0 [3/3 48] Heights: LiDAR tile 5 of 12 (0:41)");
		SIMTEST_NEAR(P.Percent, 34.0, 1e-4, "the whole bake's percent");
		SIMTEST_CHECK(P.Step == 3 && P.StepName == "Heights" && P.Detail == "LiDAR tile 5 of 12 (0:41)", "the stage and what it's doing");
		S = P.Stages();
		SIMTEST_CHECK(S[0].State == FBakeStage::EState::Done && S[1].Frac == 1.f, "the stages before are full");
		SIMTEST_CHECK(S[2].State == FBakeStage::EState::Now && S[2].Frac > 0.47f && S[2].Frac < 0.49f, "this stage is 48% full");
		P.Line("BAKE 33.0 [3/3 40] Heights: LiDAR tile 5 of 12 (0:43)");
		SIMTEST_CHECK(P.Percent == 34.f && P.Stages()[2].Frac > 0.47f, "a line saying less doesn't move a bar back");
		SIMTEST_CHECK(PercentText(P.Percent, false) == "34%", "34%");
		SIMTEST_CHECK(PercentText(99.97f, false) == "99%" && PercentText(99.97f, true) == "100%", "100% only when done");
		P.Line("BAKE DONE C:/maps/my-grampians");
		SIMTEST_CHECK(P.bDone && P.Result == "C:/maps/my-grampians" && P.Overall() == 1.f, "done: the folder and a full bar");
	}
	{
		FBakeProgress P;
		P.Line("BAKE 40 survey tile 2 of 3");
		SIMTEST_CHECK(P.Percent == 40.f && P.What == "survey tile 2 of 3" && P.Stages().empty(), "an older baker's line: the whole bar only");
		P.Line("BAKE FAILED the places stopped: ModuleNotFoundError: No module named 'ford_water'");
		SIMTEST_CHECK(P.bFailed && P.Result.find("ford_water") != std::string::npos, "a failure and why");
	}
	{
		FBakeProgress P;
		P.Line("BAKE 12.0 [2/4 30] OpenStreetMap: 17 ways");
		std::vector<FBakeStage> S = P.Stages();
		SIMTEST_CHECK(S.size() == 4 && S[1].Name == "OpenStreetMap" && S[3].Name == "Step 4", "no BAKE STEPS: this stage by its name, the rest numbered");
		SIMTEST_CHECK(!P.Line("BAKE 12.0 [9/4 30] Nonsense") || P.Step == 2, "a step past the end is ignored");
	}

	SIMTEST_SECTION("The bake screen's layout");
	for (int N = 0; N <= BakeScreen::MaxStages; ++N)
	{
		const std::string Why = BakeScreen::Check(BakeScreen::Layout(N));
		SIMTEST_CHECK(Why.empty(), (std::to_string(N) + " stages: nothing overlaps, all inside the panel" + (Why.empty() ? "" : ": " + Why)).c_str());
	}
	SIMTEST_CHECK(BakeScreen::Height(9) < 520.f, "nine stages leave room under them for Stop baking, My maps, Help and Back (720p)");
	{
		std::vector<BakeScreen::FBox> B = BakeScreen::Layout(2);
		B.push_back({"stray", 10.f, 5.f, 50.f, 10.f});
		SIMTEST_CHECK(!BakeScreen::Check(B).empty(), "the check finds two rows on top of each other");
	}

	SIMTEST_SECTION("A bake played through");
	{
		const std::vector<std::string> Made = {
			"BAKE STEPS Finding the place|OpenStreetMap|Heights",
			"BAKE 0.0 [1/3 0] Finding the place: looking up the place",
			"BAKE 1.0 [1/3 50] Finding the place: the square",
			"BAKE 2.0 [2/3 0] OpenStreetMap: the roads",
			"BAKE 6.0 [2/3 50] OpenStreetMap: 17 ways",
			"BAKE 30.0 [3/3 40] Heights: tile 2 of 5",
			"BAKE 100.0 [3/3 100] Heights: done",
			"BAKE DONE /maps/test"};
		Play(Made, "a made-up bake");
	}
	if (Argc > 1)
	{
		std::ifstream In(Argv[1]);
		SIMTEST_CHECK(In.good(), "the bake's output opens");
		std::vector<std::string> Lines;
		for (std::string L; std::getline(In, L);) Lines.push_back(L);
		Play(Lines, "test_bake.py's whole bake");
	}
	return SimTest::Finish("bake_progress_test");
}

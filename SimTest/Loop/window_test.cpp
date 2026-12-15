// Closing the game loop, stage L5 (Docs/Loop.md "Weather windows"): the same wreck in reach in one season
// and shut in another by the real ground and water state; better kit widens the window; frost firms a bog;
// the outlook says what the weather then does; a waiting wreck ages, within its cap.
#include "simtest.h"

#include "Loop/Window.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/SnowGround.h"
#include "Weather/Snow.h"

#include <cmath>
#include <string>

using namespace DeadIronLoop;
using namespace DeadIronSim;

namespace
{
FWeatherState Calm(uint32_t Seed)
{
	FWeatherState W = NewWeather(Seed, EWeatherDifficulty::Changeable, EWeatherKind::Dry);
	W.Open = W.Forest = 0.35;
	W.Flood = 0.0;
	return W;
}
// The same in late January (the clock moved on, the spells with it).
FWeatherState Winter(uint32_t Seed)
{
	FWeatherState W = Calm(Seed);
	const double To = (365.0 - EstateCalendar().StartDay + 20.0) * 24.0;
	W.Hours += To;
	for (FSpell& S : W.Spells)
	{
		S.From += To;
		S.To += To;
	}
	return W;
}
// Steps the weather as the game does (small steps), until the window's group changes; game hours, -1 none.
double ActualChange(const Place& P, FWeatherState W, const FEstateCalendar& C, const WindowFleet& F, const WindowTuning& T, double Most)
{
	const int G = ReachGroup(ReachOf(P, W, F, T).At);
	const double Dt = 1.0 / 120.0;   // half a game minute
	for (double H = Dt; H <= Most; H += Dt)
	{
		StepWeather(W, Dt);
		StepSnow(W, C, Dt);
		if (ReachGroup(ReachOf(P, W, F, T).At) != G) return H;
	}
	return -1;
}
} // namespace

int main()
{
	Json Loop;
	std::string Err;
	SIMTEST_CHECK(Json::ParseFile("Data/Loop/loop.json", Loop, &Err), "loop.json reads");
	WindowTuning T;
	SIMTEST_CHECK(Loop.Get("window") != nullptr, "loop.json has its window numbers");
	if (const Json* Wj = Loop.Get("window")) T.Read(*Wj);
	const FEstateCalendar& Cal = EstateCalendar();
	const WindowFleet None;

	SIMTEST_SECTION("where a window comes from");
	{
		SIMTEST_CHECK(PlaceOf("ford", "trees", 40, T).Kind == EWindow::Flood, "a wreck in a ford is by the water");
		SIMTEST_CHECK(PlaceOf("soft", "flood", 260, T).Kind == EWindow::Flood, "a flooded wreck is by the water, however high");
		SIMTEST_CHECK(PlaceOf("track", "barn", 260, T).Kind == EWindow::High, "one up the hill is on high ground");
		SIMTEST_CHECK(PlaceOf("soft", "trees", 60, T).Kind == EWindow::Bog, "one on soft ground low down is in a bog");
		SIMTEST_CHECK(PlaceOf("track", "buried", 60, T).Kind == EWindow::Bog, "a buried one is in a bog");
		SIMTEST_CHECK(PlaceOf("track", "fire", 60, T).Kind == EWindow::None, "a burnt-out one by a low track has no window");
		SIMTEST_CHECK(T.Lines.count("flood.shut") && T.Lines.count("bog.best") && T.Lines.count("high.shut"), "the callers have words for each window");
	}

	SIMTEST_SECTION("the same wreck, open in one season and shut in another");
	{
		const Place Ford = PlaceOf("ford", "flood", 30, T);
		FWeatherState W = Calm(7);
		SIMTEST_CHECK(ReachOf(Ford, W, None, T).At == EReach::Open, "by the water in a dry spell: open");
		W.Flood = 0.6;
		const Reach Up = ReachOf(Ford, W, None, T);
		SIMTEST_CHECK(Up.At == EReach::Shut && Up.Why.find("burn") != std::string::npos, "with the burn in spate: shut, and it says why");
		// Real rain: a heavy spell for hours fills the burns until it shuts.
		FWeatherState Wet = Calm(7);
		Wet.Spells.clear();
		Wet.Spells.push_back({EWeatherKind::Heavy, Wet.Hours, Wet.Hours + 40.0});
		double Shut = -1;
		for (double H = 0.05; H < 40.0 && Shut < 0; H += 0.05)
		{
			StepWeather(Wet, 0.05);
			StepSnow(Wet, Cal, 0.05);
			if (ReachOf(Ford, Wet, None, T).At == EReach::Shut) Shut = H;
		}
		std::printf("  heavy rain shut the ford after %.1f game hours (spate %.2f)\n", Shut, Wet.Flood);
		SIMTEST_CHECK(Shut > 0.5 && Shut < 12.0, "hours of heavy rain bring the burn up over it");

		const Place High = PlaceOf("track", "trees", 300, T);
		FWeatherState S = Calm(9);
		SIMTEST_CHECK(ReachOf(High, S, None, T).At == EReach::Open, "high ground with no snow: open");
		for (double& D : S.Snow) D = 0.4;
		SIMTEST_CHECK(ReachOf(High, S, None, T).At == EReach::Shut, "with 40 cm lying up there: shut");
		WindowFleet Snowy;
		Capabilities Chains;
		Chains.Snow = 3;
		Snowy.Add(Chains);
		const Reach K = ReachOf(High, S, Snowy, T);
		SIMTEST_CHECK(K.At == EReach::Hard && K.bKit, "a truck on chains widens the window: hard going, not shut");
		for (double& D : S.Snow) D = 0.9;
		SIMTEST_CHECK(ReachOf(High, S, Snowy, T).At == EReach::Shut, "but not through any depth");

		const Place Ford2 = PlaceOf("ford", "", 20, T);
		FWeatherState F2 = Calm(3);
		F2.Flood = 0.55;
		WindowFleet Wader;
		Capabilities Snorkel;
		Snorkel.WadeM = 1.3;
		Wader.Add(Snorkel);
		SIMTEST_CHECK(ReachOf(Ford2, F2, None, T).At == EReach::Shut && ReachOf(Ford2, F2, Wader, T).At == EReach::Hard, "a truck with a snorkel gets through a burn that is up");

		F2.Flood = 0.5;
		SIMTEST_CHECK(ReachOf(Ford2, F2, None, T).At == EReach::Shut, "in changeable weather a burn half up shuts it");
		F2.Difficulty = EWeatherDifficulty::Settled;
		SIMTEST_CHECK(ReachOf(Ford2, F2, None, T).At != EReach::Shut, "settled weather is more forgiving");
		F2.Difficulty = EWeatherDifficulty::Wet;
		F2.Flood = 0.4;
		SIMTEST_CHECK(ReachOf(Ford2, F2, None, T).At == EReach::Shut, "wet weather shuts it sooner");
	}

	SIMTEST_SECTION("a bog, best in a hard frost");
	{
		const Place Bog = PlaceOf("soft", "buried", 60, T);
		FWeatherState W = Winter(11);
		W.Open = 0.9;
		SIMTEST_CHECK(ReachOf(Bog, W, None, T).At == EReach::Shut, "a waterlogged bog: shut");
		WindowFleet Long;
		Capabilities Winch;
		Winch.WinchKg = 4000;
		Winch.WinchLine = 76;
		Long.Add(Winch);
		SIMTEST_CHECK(ReachOf(Bog, W, Long, T).bKit, "a long winch line reaches it from the track");
		// A cold snap in winter: the frost goes into the ground and it is the best time.
		W.Chill = -7;
		double Best = -1;
		for (double H = 0.05; H < 48.0 && Best < 0; H += 0.05)
		{
			StepWeather(W, 0.05);
			StepSnow(W, Cal, 0.05);
			if (ReachOf(Bog, W, None, T).At == EReach::Best) Best = H;
		}
		std::printf("  a cold snap froze the bog after %.1f game hours (frost %.2f)\n", Best, FrostAt(W, 60));
		SIMTEST_CHECK(Best > 0 && Best < 30, "a hard frost makes the bog the best it gets");
		SIMTEST_CHECK(GroundSnowOf(W).FrostAt(60) >= T.FrostBest, "the frost is in the ground the trucks drive on");
		SIMTEST_CHECK(FGroundSnow::FrostFirm(GroundSnowOf(W).FrostAt(60)) < 0.5, "and frozen ground is firmer under a wheel");
		SIMTEST_CHECK(FGroundSnow::FrostFirm(0.0) == 1.0, "thawed ground is as soft as ever");
		W.Chill = 8;
		for (int I = 0; I < 600; ++I)
		{
			StepWeather(W, 0.05);
			StepSnow(W, Cal, 0.05);
		}
		SIMTEST_CHECK(FrostAt(W, 60) < 0.05, "a thaw takes the frost out again");
	}

	SIMTEST_SECTION("the outlook says what the weather then does");
	{
		const Place Ford = PlaceOf("ford", "flood", 30, T);
		const Place Bog = PlaceOf("soft", "", 60, T);
		int Changes = 0, Right = 0;
		for (uint32_t Seed = 1; Seed <= 40; ++Seed)
		{
			FWeatherState W = NewWeather(Seed, EWeatherDifficulty::Wet, EWeatherKind::Dry);
			// A while in, so the ground and the burns have their own state.
			for (int I = 0; I < int(Seed % 7) * 40; ++I) StepWeather(W, 0.05);
			for (const Place& P : {Ford, Bog})
			{
				const Outlook O = OutlookOf(P, W, Cal, None, T);
				const double Real = ActualChange(P, W, Cal, None, T, T.Ahead);
				if (O.ChangeIn < 0 && Real < 0) continue;
				++Changes;
				if (O.ChangeIn >= 0 && Real >= 0 && std::fabs(O.ChangeIn - Real) <= 1.0) ++Right;
				else std::printf("  seed %u %s: said %.2f h, came at %.2f h\n", Seed, WindowKey(P.Kind), O.ChangeIn, Real);
			}
		}
		std::printf("  %d of %d changes came within a game hour of the outlook\n", Right, Changes);
		SIMTEST_CHECK(Changes >= 5, "the windows open and shut over the seeds");
		SIMTEST_CHECK(Right * 10 >= Changes * 9, "the outlook matches the weather that then arrives (nine in ten within the hour)");

		FWeatherState W = Calm(5);
		W.Flood = 0.7;
		W.Spells.clear();
		W.Spells.push_back({EWeatherKind::Dry, W.Hours, W.Hours + 60.0});
		const Outlook O = OutlookOf(Ford, W, Cal, None, T);
		const std::string Line = OutlookLine(Ford, O, 22.0);
		std::printf("  %s\n", Line.c_str());
		SIMTEST_CHECK(O.Now.At == EReach::Shut && O.ChangeIn > 0, "a burn in spate under a dry spell goes down");
		SIMTEST_CHECK(Line.rfind("Shut: the burn is up over it.", 0) == 0 && Line.find("Likely open again about") != std::string::npos, "the card says shut, why, and when it opens");
		SIMTEST_CHECK(!CallerLine(Ford, O, T, 1).empty(), "the caller has something to say of it");
		SIMTEST_CHECK(OutlookLine(PlaceOf("track", "fire", 40, T), O, 10.0).empty(), "a wreck with no window has no outlook line");
	}

	SIMTEST_SECTION("a waiting wreck ages, within its cap");
	{
		const Place Ford = PlaceOf("ford", "flood", 30, T);
		Weathering A;
		FWeatherState W = Calm(2);
		W.Open = 0.8;
		W.Flood = 0.6;
		for (int I = 0; I < 20; ++I) A.Step(Ford, W, 1.0, T);
		SIMTEST_CHECK(A.Rust(T) > 0.0 && A.Grime(T) > 0.0, "a wet, flooded wait adds rust and silt");
		Weathering Dry;
		W.Open = 0.35;
		W.Flood = 0;
		for (int I = 0; I < 20; ++I) Dry.Step(Ford, W, 1.0, T);
		SIMTEST_CHECK(Dry.Rust(T) == 0.0, "a dry wait adds nothing");
		W.Open = 0.9;
		W.Flood = 0.9;
		for (int I = 0; I < 5000; ++I) A.Step(Ford, W, 1.0, T);
		SIMTEST_CHECK(A.Rust(T) <= T.RustCap + 1e-12 && A.Grime(T) <= T.GrimeCap + 1e-12, "however long it waits, the damage is capped");
		Weathering B;
		SIMTEST_CHECK(B.Load(A.Save()) && std::fabs(B.WetHours - A.WetHours) < 0.01, "the wait is saved and read back");
	}
	return SimTest::Finish("window_test");
}

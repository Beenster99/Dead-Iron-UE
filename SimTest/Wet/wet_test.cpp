// Water's marks and water that changes (Source/DeadIron/Sim/Wet, Docs/Wet.md).
#include "simtest.h"

#include "Weather/EstateWeather.h"
#include "Wet/BodyWet.h"
#include "Wet/FordDanger.h"
#include "Wet/Puddle.h"
#include "Wet/Spate.h"
#include "Wet/WetTracks.h"

#include <cmath>
#include <cstdio>

using namespace DeadIronSim;

namespace
{
// A ford: in at Depth m of water for Seconds at Flow m/s past her.
void Ford(FBodyWet& S, double Depth, double Seconds, double Flow, double Bow = 0.0)
{
	FBodyWetIn In;
	In.WaterNow = Depth;
	In.Bow = Bow;
	In.Flow = Flow;
	for (int I = 0; I < int(Seconds * 10); ++I) StepBodyWet(S, In, 0.1, 0.1 / 75.0);
}

// Out of the water for GameHours, in Rain, under a roof or not.
void Wait(FBodyWet& S, double GameHours, double Rain = 0.0, bool bCovered = false)
{
	FBodyWetIn In;
	In.Rain = Rain;
	In.bCovered = bCovered;
	for (int I = 0; I < 600; ++I) StepBodyWet(S, In, GameHours * 75.0 / 600, GameHours / 600);
}

void WetLine()
{
	SIMTEST_SECTION("The wet line: up to the water and its bow wave, drying back over a game hour or so");
	FBodyWet S;
	Ford(S, 0.55, 8, 0.6, 0.12);
	SIMTEST_NEAR(S.WetLine, 0.67, 1e-9, "the line stands at the water plus her bow wave");
	SIMTEST_NEAR(S.Wet, 1.0, 1e-12, "soaked below it");
	Ford(S, 0.3, 4, 0.6);
	SIMTEST_NEAR(S.WetLine, 0.67, 1e-9, "shallower water after doesn't lower it");
	Wait(S, 0.5);
	SIMTEST_CHECK(S.Wet > 0.4 && S.Wet < 0.75, "half an hour on, still damp");
	SIMTEST_NEAR(S.WetLine, 0.67, 1e-9, "the line stays where it got to while she dries");
	Wait(S, 1.0);
	SIMTEST_NEAR(S.Wet, 0.0, 1e-12, "dry after a game hour and a half");
	SIMTEST_NEAR(S.WetLine, 0.0, 1e-12, "and the line has gone");

	FBodyWet R;
	Ford(R, 0.55, 8, 0.6);
	Wait(R, 1.0, 1.0);
	SIMTEST_CHECK(R.Wet > 0.8, "in heavy rain she hardly dries");
	SIMTEST_CHECK(R.RainWet > 0.95, "and is wet all over");
	FBodyWet Shed;
	Wait(Shed, 1.0, 1.0, true);
	SIMTEST_NEAR(Shed.RainWet, 0.0, 1e-12, "under a roof the rain doesn't reach her");
	Wait(R, 2.0, 0.0);
	SIMTEST_NEAR(R.RainWet, 0.0, 1e-9, "the rain's wet dries off after");
}

void Washing()
{
	SIMTEST_SECTION("Mud builds up slowly: how muddy she is says how long she has been in it (0.11)");
	auto Bogged = [](double Seconds) {
		FBodyWet T;
		FBodyWetIn Bog;
		Bog.Slip = 3.0;       // spinning in soft ground
		Bog.SoftSpeed = 1.5;
		for (int I = 0; I < int(Seconds * 10); ++I) StepBodyWet(T, Bog, 0.1, 0.1 / 75.0);
		return T;
	};
	auto Field = [](double Seconds) {
		FBodyWet T;
		FBodyWetIn In;
		In.SoftSpeed = 8.0 * 0.5;   // 30 km/h over a soft field, no spinning
		for (int I = 0; I < int(Seconds); ++I) StepBodyWet(T, In, 1.0, 1.0 / 75.0);
		return T;
	};
	{
		const FBodyWet Ten = Bogged(10), Min = Bogged(60), Three = Bogged(180), Eight = Bogged(480);
		std::printf("       spinning in a bog, her sills: 10 s %.3f, 1 min %.2f, 3 min %.2f, 8 min %.2f\n", Ten.Dirt[0], Min.Dirt[0], Three.Dirt[0], Eight.Dirt[0]);
		SIMTEST_CHECK(Ten.Dirt[0] > 0.0 && Ten.Dirt[0] < 0.05, "ten seconds spinning: hardly a mark (0.10 caked her in two)");
		SIMTEST_CHECK(Min.Dirt[0] > 2 * Ten.Dirt[0] && Min.Dirt[0] < 0.3, "a minute: some");
		SIMTEST_CHECK(Three.Dirt[0] > Min.Dirt[0] + 0.15 && Three.Dirt[0] < 0.85, "three minutes: more again");
		SIMTEST_CHECK(Eight.Dirt[0] > 0.95, "eight minutes: caked");
		const FBodyWet F5 = Field(300), F10 = Field(600), F20 = Field(1200);
		std::printf("       a soft field at 30 km/h, her sills: 5 min %.2f, 10 min %.2f, 20 min %.2f\n", F5.Dirt[0], F10.Dirt[0], F20.Dirt[0]);
		// (7 Dec 2026, "hardly any splattering" after a lot of mud: half muddy in five minutes, caked in ten.)
		SIMTEST_CHECK(F5.Dirt[0] > 0.3 && F5.Dirt[0] < 0.65, "driving a soft field: half muddy after five minutes");
		SIMTEST_CHECK(F10.Dirt[0] > F5.Dirt[0] + 0.2, "more after ten");
		SIMTEST_CHECK(F20.Dirt[0] > 0.95, "caked after twenty");
	}

	SIMTEST_SECTION("Washing: a ford takes fresh mud off and the old grime slowly, by height; a rut's puddle doesn't wash");
	FBodyWet S = Bogged(600);
	SIMTEST_CHECK(S.Dirt[0] > 0.8, "ten minutes spinning in a bog cakes her sills");
	SIMTEST_CHECK(S.Dirt[2] > 0.8, "and up to the wheel arches");
	SIMTEST_NEAR(S.Dirt[5], 0.0, 1e-12, "but not her cab roof's height");
	{
		const FBodyWet Two = Bogged(120);
		SIMTEST_CHECK(Two.Dirt[3] < Two.Dirt[2], "less toward the top of the wheels' reach");
	}
	const double Above = S.Dirt[3];
	{
		// Sitting in a waterlogged rut, still spinning: muddy water, which wets her and takes nothing off.
		FBodyWet P = Bogged(120);
		const double Was = P.Dirt[0];
		FBodyWetIn Rut;
		Rut.Puddle = 0.3;
		Rut.Slip = 3.0;
		Rut.SoftSpeed = 1.5;
		for (int I = 0; I < 300; ++I) StepBodyWet(P, Rut, 0.1, 0.1 / 75.0);
		SIMTEST_CHECK(P.Dirt[0] > Was, "half a minute in a rut's puddle: the mud still builds (0.10 washed it off as it went on)");
		SIMTEST_CHECK(P.Wet > 0.99 && P.WetLine >= 0.3, "and the puddle wets her");
	}

	Ford(S, 0.7, 5, 1.2);
	SIMTEST_CHECK(S.Dirt[0] > 0.0 && S.Dirt[0] < 0.4, "five seconds in a running ford: much of the mud off below the water, not all");
	Ford(S, 0.7, 10, 1.2);
	SIMTEST_CHECK(S.Dirt[0] <= 0.0 && S.Dirt[1] <= 0.0, "fifteen seconds: the mud is off below the water");
	SIMTEST_NEAR(S.Dirt[3], Above, 1e-12, "above the water the mud stays");
	Ford(S, 0.7, 60, 1.2);
	SIMTEST_NEAR(S.Dirt[0], -BodyWetConfig().MostClean, 1e-9, "a minute more: cleaner than her own grime, as far as it goes");
	const double Still = [] {
		FBodyWet T;
		Ford(T, 0.7, 20, 0.0);
		return T.Dirt[0];
	}();
	SIMTEST_CHECK(S.Dirt[0] < Still, "running water washes faster than still");
	SIMTEST_CHECK(DirtAt(S, 0.125) < 0.0 && DirtAt(S, 0.875) > 0.0, "the material's reading follows the bands");

	Wait(S, 1.0, 1.0);
	SIMTEST_CHECK(S.Dirt[3] < Above * 0.85, "rain rinses some of the fresh mud left above the line");
	FBodyWet C;
	Ford(C, 0.7, 60, 1.0);
	const double Clean = C.Dirt[0];
	Wait(C, 10.0);
	SIMTEST_CHECK(C.Dirt[0] > Clean && C.Dirt[0] < 0.0, "washed paint dulls back over the hours");

	SIMTEST_SECTION("What travels: a dozen bytes a truck, close enough to draw the same");
	const FBodyWet Back = UnpackBodyWet(PackBodyWet(S));
	SIMTEST_NEAR(Back.WetLine, S.WetLine, 0.005, "the line to the centimetre");
	SIMTEST_NEAR(Back.Wet, S.Wet, 0.5 / 255, "the wet");
	for (int B = 0; B < WetBands; ++B) SIMTEST_CHECK(std::fabs(Back.Dirt[B] - S.Dirt[B]) <= 0.5 / 127 + 1e-12, "a band's dirt");
	SIMTEST_CHECK(PackBodyWet(Back) == PackBodyWet(S), "packing what was unpacked changes nothing");
	SIMTEST_CHECK(sizeof(FBodyWetWire) <= 12, "twelve bytes");
}

void TrackWindowWork()
{
	struct FCount : IWornGround
	{
		mutable int Calls = 0;
		double Change(double, double, int) const override { return 0; }
		bool AnyIn(double, double, double, double) const override { return true; }
		int PrintsAt(double, double, double, FTreadPrint*, int) const override { ++Calls; return 0; }
	} Count;
	FWetTracks W;
	W.SetWorn(&Count);
	W.Follow(0, 0);
	Count.Calls = 0;
	for (int X = 1; X <= 32; ++X)
	{
		const int Before = Count.Calls;
		W.Follow(X, 0);
		SIMTEST_CHECK(Count.Calls - Before <= 16 * W.Size(), "small moves bound the print refresh");
	}
	SIMTEST_CHECK(Count.Calls == 128 * W.Size(), "all 32 m of entering ground refreshed");
	Count.Calls = 0;
	W.Follow(32, -4);
	SIMTEST_CHECK(Count.Calls == 16 * W.Size(), "negative row crossing refreshes the same strip");
	W.Follow(-400, 300);
	SIMTEST_CHECK(Count.Calls == 16 * W.Size() + W.Size() * W.Size(), "a teleport refreshes the entire window");
}

void Tracks()
{
	SIMTEST_SECTION("Wet tyre tracks: dark on the far bank, fading along the ground and with time");
	FWetTracks W;
	W.Follow(0, 0);
	FTyreWet T;
	const double Now = 10.0;
	// Through the ford (x -10..0), out up the bank to x = 60.
	for (double X = -10; X <= 60; X += 0.2) W.Roll(T, X, 0.0, 0.3, X < 0 ? 0.3 : 0.0, Now, 1.0);
	const auto Cell = [&](double X) { return W.At(int(std::floor(X / 0.25)), 0, Now, 1.0); };
	SIMTEST_NEAR(Cell(-5), 0.0, 1e-12, "no print in the water itself");
	SIMTEST_CHECK(Cell(0.5) > 0.8, "a dark print just out of the water");
	SIMTEST_CHECK(Cell(30) > 0.25 && Cell(30) < 0.4, "a third as dark thirty metres on");
	SIMTEST_CHECK(Cell(5) > Cell(15) && Cell(15) > Cell(45), "fainter the further she goes");
	SIMTEST_NEAR(W.At(int(std::floor(0.5 / 0.25)), 6, Now, 1.0), 0.0, 1e-12, "nothing beside the tyre's path");
	const double Later = W.At(2, 0, Now + 0.4, 1.0);
	SIMTEST_NEAR(Later, Cell(0.5) / std::exp(1.0), 1e-6, "a third as dark again after FadeHours");
	SIMTEST_CHECK(W.At(2, 0, Now + 0.4, 0.3) > Later, "slower to dry on a damp day");
	SIMTEST_NEAR(ClockAge(23.5, 0.25), 0.75, 1e-12, "the clock's age wraps over midnight");
	int X0, Y0, X1, Y1;
	SIMTEST_CHECK(W.TakeDirty(X0, Y0, X1, Y1), "there is something to upload");
	SIMTEST_CHECK(!W.TakeDirty(X0, Y0, X1, Y1), "and then nothing");

	SIMTEST_SECTION("The window follows the viewer and wipes what comes into it");
	W.Follow(200, 0);   // far enough that x = 0 has left the window
	SIMTEST_NEAR(Cell(0.5), 0.0, 1e-12, "out of the window: nothing");
	W.Follow(0, 0);
	SIMTEST_NEAR(Cell(0.5), 0.0, 1e-12, "back again: wiped, not the old print");
	FTyreWet J;
	W.Roll(J, 0, 0, 0.3, 0.5, Now, 1.0);
	W.Roll(J, 40, 0, 0.3, 0.0, Now, 1.0);
	SIMTEST_NEAR(Cell(20), 0.0, 1e-12, "a jump (a respawn) leaves no print across it");
}

void Puddles()
{
	SIMTEST_SECTION("Puddles: the ruts fill with the weather, flat across the hollow");
	using namespace Puddle;
	SIMTEST_CHECK(Fill(0.35, 0.0) <= 0.1 + 1e-12, "next to nothing at the map's usual wetness");
	SIMTEST_NEAR(Fill(0.12, 0.0), 0.0, 1e-12, "empty in a dry spell");
	SIMTEST_CHECK(Fill(0.6, 0.5) > 0.5, "over half full once a long rain has wet the ground through");
	SIMTEST_NEAR(Fill(0.8, 0.0), 1.0, 1e-12, "brim full waterlogged");
	SIMTEST_CHECK(Fill(0.35, 1.0) < 0.3, "a downpour on dry ground doesn't fill them at once: they come with time");
	const double Bog = Holding(0.9), Track = Holding(0.05);
	SIMTEST_NEAR(Bog, 1.0, 1e-12, "bog holds all of it");
	SIMTEST_NEAR(Track, 0.2, 1e-12, "a firm track lets most drain");
	// A rut 0.3 m deep in bog with its wall at 0.1 m: one level across both.
	const double Lv = Level(0.3, Bog, 0.5);
	SIMTEST_NEAR(Lv, -0.3 * (1 - 0.75 * 0.5), 1e-12, "half filled: three eighths of the way up the hollow");
	SIMTEST_NEAR(Depth(-0.3, 0.3, Bog, 0.5), 0.3 * 0.75 * 0.5, 1e-12, "11 cm deep in the bottom");
	SIMTEST_NEAR(Level(0.3, Bog, 1.0), -0.075, 1e-12, "never brim full: a quarter of the hollow stays dry");
	SIMTEST_NEAR(Depth(-0.012, 0.012, Bog, 1.0), 0.0, 1e-12, "a tyre's print (12 mm) holds no water");
	SIMTEST_CHECK(Depth(-0.04, 0.04, Bog, 1.0) > 0.0 && Depth(-0.04, 0.04, Bog, 1.0) < 0.75 * 0.04, "a 4 cm press holds a little");
	SIMTEST_NEAR(Depth(-0.1, 0.3, Bog, 0.5), 0.0, 1e-12, "the wall above it is dry");
	SIMTEST_NEAR(Depth(-0.2, 0.3, Bog, 0.5) + (-0.2), Depth(-0.25, 0.3, Bog, 0.5) + (-0.25), 1e-12, "the surface is flat");
	SIMTEST_NEAR(Depth(0.0, 0.0, Bog, 1.0), 0.0, 1e-12, "no hollow, no water");
	SIMTEST_CHECK(Depth(-0.3, 0.3, Track, 1.0) < 0.07, "a track's rut after rain: a shallow skim");
	SIMTEST_NEAR(Look(0.0), 0.0, 1e-12, "no water, no look");
	SIMTEST_NEAR(Look(0.002), 0.0, 1e-12, "a 2 mm film reads as wet mud, not water");
	SIMTEST_NEAR(Look(0.012), 1.0, 1e-12, "12 mm reads as water");
}

void Spate()
{
	SIMTEST_SECTION("The spate: a burn comes up fast and goes fast, the river slow, high and long");
	FSpate S;
	double BurnPeakAt = 0, RiverPeakAt = 0, BurnPeak = 0, RiverPeak = 0;
	const double Dh = 1.0 / 60;
	for (int I = 0; I < 60 * 24; ++I)
	{
		const double H = I * Dh;
		const double Rain = H < 3.0 ? 1.0 : 0.0;   // three hours of downpour
		StepSpate(S, Rain, 0.8, Dh);
		const double B = RiseMetres(S, EWaterClass::Burn), R = RiseMetres(S, EWaterClass::River);
		if (B > BurnPeak) BurnPeak = B, BurnPeakAt = H;
		if (R > RiverPeak) RiverPeak = R, RiverPeakAt = H;
	}
	std::printf("       burn peaks %.2f m at %.1f h, river %.2f m at %.1f h\n", BurnPeak, BurnPeakAt, RiverPeak, RiverPeakAt);
	SIMTEST_CHECK(BurnPeakAt > 2.5 && BurnPeakAt < 3.7, "the burn peaks as the rain stops");
	SIMTEST_CHECK(RiverPeakAt > BurnPeakAt + 1.0, "the river peaks hours after");
	SIMTEST_CHECK(RiverPeak > BurnPeak, "and higher");
	SIMTEST_CHECK(RiseMetres(S, EWaterClass::Burn) < 0.02, "a day on the burn is back down");
	FSpate Dry;
	StepSpate(Dry, 1.0, 0.1, 1.0);
	FSpate Wet;
	StepSpate(Wet, 1.0, 0.9, 1.0);
	SIMTEST_CHECK(RiseMetres(Wet, EWaterClass::Burn) > 1.5 * RiseMetres(Dry, EWaterClass::Burn), "rain on soaked ground runs off more");
	FSpate A, B;
	for (int I = 0; I < 60; ++I) StepSpate(A, 0.7, 0.6, 1.0 / 60);
	StepSpate(B, 0.7, 0.6, 1.0);
	SIMTEST_NEAR(RiseMetres(A, EWaterClass::River), RiseMetres(B, EWaterClass::River), 0.01, "much the same in one step or sixty");
	SIMTEST_CHECK(WaterClassOf("river") == EWaterClass::River && WaterClassOf("stream") == EWaterClass::Burn, "features.json's kinds");

	SIMTEST_SECTION("Ford danger: depth against her wading, depth x speed against the current's push");
	using namespace FordDanger;
	SIMTEST_CHECK(Level(0.18, 0.7) == EFordLevel::Easy, "the estate's fords as made: easy");
	SIMTEST_CHECK(Level(0.4, 1.0) == EFordLevel::Risky, "knee deep and pushing: risky");
	SIMTEST_CHECK(Level(0.7, 0.8) == EFordLevel::Impassable, "over her wading depth");
	SIMTEST_CHECK(Level(0.5, 2.2) == EFordLevel::Impassable, "shallow enough but too fast");
	SIMTEST_CHECK(Level(0.7, 0.8, FWader{1.0, 2.0}) == EFordLevel::Risky, "a lorry wades what a light truck can't");
}

void FloodDay()
{
	SIMTEST_SECTION("A day of weather: the yard's ford (Saddell Water) easy, impassable, easy again");
	// Dry till 10:00, a wet front from 10:00 (heavy to 15:00, steady to 17:00), then dry: the estate's
	// own weather rules (EstateWeather) step the ground's wetness; the spate follows them.
	FWeatherState W;
	W.Spells = {{EWeatherKind::Dry, 0, 4}, {EWeatherKind::Heavy, 4, 9}, {EWeatherKind::Steady, 9, 11}, {EWeatherKind::Dry, 11, 500}};
	FSpate S;
	const double Base = 0.18;   // features.json: the fords' depth as made
	EFordLevel Morning = EFordLevel::Impassable, Worst = EFordLevel::Easy, Next = EFordLevel::Impassable;
	double WorstAt = -1, EasyAgainAt = -1;
	const double Dh = 1.0 / 60;
	for (int I = 0; I <= 60 * 30; ++I)
	{
		const double H = I * Dh, Clock = 6.0 + H;
		const FWeatherNow N = WeatherNow(&W);
		const double Depth = Base + RiseMetres(S, EWaterClass::River);
		const EFordLevel L = FordDanger::Level(Depth, FlowSpeed(S, EWaterClass::River));
		if (Clock <= 9.0) Morning = L;
		if (L > Worst) Worst = L, WorstAt = Clock;
		if (WorstAt > 0 && L == EFordLevel::Easy && EasyAgainAt < 0) EasyAgainAt = Clock;
		if (Clock >= 6.0 + 29.5) Next = L;
		StepSpate(S, N.Rain, N.Open, Dh);
		StepWeather(W, Dh);
	}
	std::printf("       impassable from %.1f h, easy again at %.1f h (clock)\n", WorstAt, EasyAgainAt);
	SIMTEST_CHECK(Morning == EFordLevel::Easy, "easy in the morning");
	SIMTEST_CHECK(Worst == EFordLevel::Impassable, "impassable in the spate");
	SIMTEST_CHECK(WorstAt > 11.0 && WorstAt < 17.0, "by the afternoon, hours into the rain");
	SIMTEST_CHECK(EasyAgainAt > 18.0, "still up into the evening after the rain stops");
	SIMTEST_CHECK(Next == EFordLevel::Easy, "easy again the next morning");
}
} // namespace

int main()
{
	WetLine();
	Washing();
	TrackWindowWork();
	Tracks();
	Puddles();
	Spate();
	FloodDay();
	return SimTest::Finish("wet_test");
}

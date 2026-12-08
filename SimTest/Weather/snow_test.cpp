// Cold and snow (Sim/Weather/Snow, Sim/Vehicle/SnowGround.h, Docs/Weather.md "Snow"): the air by season,
// hour and height, snow by the calendar and on the hill, lying, thawing to slush and ice, the meltwater,
// the sky's words, drifts, and grip and drag by difficulty.
#include "Weather/Snow.h"
#include "Weather/Precip.h"
#include "Weather/SnowField.h"

#include <cmath>
#include <cstdio>

using namespace DeadIronSim;

static int Fails = 0;
static void Check(bool Ok, const char* What)
{
	std::printf("%s  %s\n", Ok ? "ok  " : "FAIL", What);
	if (!Ok) ++Fails;
}

// A held spell of Kind from game hour 0, the clock on to a day of the year and hour.
static FWeatherState Held(EWeatherKind Kind, int DayOfYear, double Hour, double Chill = 0.0)
{
	const FEstateCalendar& C = EstateCalendar();
	FWeatherState W = NewWeather(7, EWeatherDifficulty::Changeable, Kind);
	const double Days = (DayOfYear - C.StartDay + 365) % 365;
	W.Hours = Days * 24.0 + (Hour - C.StartHour);
	W.Spells = {{Kind, 0.0, W.Hours + 2000.0}};
	W.Chill = Chill;
	return W;
}

int main()
{
	const FEstateCalendar& C = EstateCalendar();
	// --- The air ---
	double Jan = 0.0, Jul = 0.0;
	int N = 0;
	for (int K = 0; K < 200; ++K)
	{
		// Many spells (their own chills), at the day's mean hour.
		FWeatherState A = Held(EWeatherKind::Dry, 20, 9.0), B = Held(EWeatherKind::Dry, 201, 9.0);
		A.Spells[0].From = K * 0.37;
		B.Spells[0].From = K * 0.37;
		Jan += AirAt(A, C, 0.0);
		Jul += AirAt(B, C, 0.0);
		++N;
	}
	Jan /= N;
	Jul /= N;
	std::printf("     mean air 09:00: January %.1f C, July %.1f C\n", Jan, Jul);
	Check(Jan > 1.0 && Jan < 6.0 && Jul > 11.0 && Jul < 17.0, "Kintyre's coast: cool winters, mild summers");
	const FWeatherState Noon = Held(EWeatherKind::Dry, 200, 15.0), Dawn = Held(EWeatherKind::Dry, 200, 4.0);
	Check(AirAt(Noon, C, 0.0) - AirAt(Dawn, C, 0.0) > 5.0, "a clear day warms well over a clear night");
	Check(std::fabs(AirAt(Noon, C, 0.0) - AirAt(Noon, C, 400.0) - 2.6) < 1e-9, "400 m up the hill is 2.6 C colder");
	Check(AirAt(Held(EWeatherKind::Dry, 200, 15.0, -5.0), C, 0.0) == AirAt(Noon, C, 0.0) - 5.0, "a held chill takes it straight off");
	// Cold snaps come more often in winter.
	int SnapsWinter = 0, SnapsSummer = 0;
	for (int K = 0; K < 1000; ++K)
	{
		const FSpell S{EWeatherKind::Showers, K * 3.7, K * 3.7 + 3.0};
		SnapsWinter += SpellChill(S, 20) < -3.0;
		SnapsSummer += SpellChill(S, 200) < -3.0;
	}
	Check(SnapsWinter > 300 && SnapsSummer < 180 && SnapsSummer > 60, "cold snaps: about two in five winter spells, one in eight in summer");

	// --- Snow falls, lies, thaws ---
	// A cold snowy January night: heavy snow for six hours at -3 C.
	FWeatherState W = Held(EWeatherKind::Heavy, 20, 22.0, -9.0);
	const double Air0 = AirAt(W, C, 0.0);
	std::printf("     the snowy night: %.1f C at the yard\n", Air0);
	TorqueWeather::State Sky = SkyWeather(W, FEstateClock{W.Hours}, C);
	ColdSky(Sky, W, C, 5.0);
	Check(Sky.Snow > 2.0 && Sky.Rain < 0.01 && Sky.Code == 75 && Sky.Visibility < 1500.0, "heavy snow falls, not rain, and closes the view in");
	for (int K = 0; K < 360; ++K) StepWeather(W, 1.0 / 60.0), StepSnow(W, C, 1.0 / 60.0);
	std::printf("     after six hours: %.0f cm at the yard, %.0f cm at 480 m\n", W.Snow[0] * 100.0, W.Snow[4] * 100.0);
	Check(W.Snow[0] > 0.12 && W.Snow[0] < 0.4, "six hours of heavy snow lies 12 to 40 cm deep");
	Check(W.Snow[4] >= W.Snow[0], "deeper (or as deep) on the hill");
	Sky = SkyWeather(W, FEstateClock{W.Hours}, C);
	ColdSky(Sky, W, C, 5.0);
	Check(Sky.SnowDepth > 0.1 && TorqueWeather::SnowCover(Sky) > 0.9, "the sky sees the snow lying: the snow light comes on");
	// The thaw: mild rain on it.
	W.Chill = 2.0;
	const double Open0 = W.Open, Flood0 = W.Flood, Deep0 = W.Snow[0];
	for (int K = 0; K < 240; ++K) StepWeather(W, 1.0 / 60.0), StepSnow(W, C, 1.0 / 60.0);
	Check(W.Snow[0] < 0.7 * Deep0, "mild rain thaws it");
	Check(W.Slush > 0.9, "thawing snow is slush");
	Check(W.Open > Open0 && W.Flood > Flood0, "its meltwater soaks the ground and fills the burns");
	// And a hard frost after: the slush is ice.
	W.Chill = -10.0;
	W.Spells = {{EWeatherKind::Dry, W.Hours - 1.0, W.Hours + 2000.0}};
	for (int K = 0; K < 120; ++K) StepWeather(W, 1.0 / 60.0), StepSnow(W, C, 1.0 / 60.0);
	Check(W.Ice > 0.5 && W.Slush < 0.1, "slush refreezes to ice");
	// Autumn on the hill: cold enough up there, rain in the yard.
	FWeatherState Hill = Held(EWeatherKind::Steady, 300, 6.0, -5.0);
	Sky = SkyWeather(Hill, FEstateClock{Hill.Hours}, C);
	TorqueWeather::State Yard = Sky, Top = Sky;
	ColdSky(Yard, Hill, C, 5.0);
	ColdSky(Top, Hill, C, 450.0);
	std::printf("     late October cold spell: %.1f C in the yard, %.1f C at 450 m\n", Yard.Air, Top.Air);
	Check(Yard.Snow < 0.05 && Top.Snow > 0.5, "on the high ground it snows while the yard has rain");
	// Summer: never.
	FWeatherState Summer = Held(EWeatherKind::Heavy, 200, 4.0);
	Sky = SkyWeather(Summer, FEstateClock{Summer.Hours}, C);
	ColdSky(Sky, Summer, C, 480.0);
	Check(Sky.Snow == 0.0, "no snow in July, even on the top");

	// --- Drifts ---
	double Lo = 9.0, Hi = 0.0, Sum = 0.0;
	for (int I = 0; I < 400; ++I)
	{
		const double D = DriftAt(I * 1.7, I * 0.9 - 50.0);
		Lo = std::fmin(Lo, D);
		Hi = std::fmax(Hi, D);
		Sum += D;
	}
	Check(Lo >= 0.35 && Hi > 1.4 && Hi <= 2.15 && std::fabs(Sum / 400.0 - 1.0) < 0.2, "drifts: blown thin on the rises, deep in the drifts, about the open depth overall");
	Check(SnowHash01(-3, 7) == SnowHash01(-3, 7) && SnowHash01(1, 2) != SnowHash01(2, 1), "the drift hash is fixed (the shader's is the same)");
	// The wind's drifts: still air is DriftAt's; a lee face gathers more than a face into the wind.
	Check(std::fabs(WindDrift(10.0, 20.0, 1.0, 0.0, 0.0, 0.0, 0.0) - DriftAt(10.0, 20.0)) < 1e-9, "no wind: the drifts are the still ones");
	{
		double Lee = 0.0, Into = 0.0;
		for (int I = 0; I < 200; ++I)
		{
			Lee += WindDrift(I * 2.3, I * 1.1, 0.71, -0.71, 1.0, 0.15, -0.15);
			Into += WindDrift(I * 2.3, I * 1.1, 0.71, -0.71, 1.0, -0.15, 0.15);
		}
		Check(Lee > Into * 1.5, "a slope turned from the wind gathers snow, one into it is scoured");
	}
	// The marks: a boot pressed in packs the snow there and nowhere else; fresh snow fills it back in; a
	// mark 64 m off is forgotten as the camera moves on.
	{
		FSnowField F;
		F.SetFocus(100.0, 200.0);
		F.Press(101.0, 200.0, 0.15, 0.055, 0.0, 0.85, 0);
		const double In = F.PressAt(101.0, 200.0), Beside = F.PressAt(101.0, 200.3);
		Check(In > 0.8 && Beside == 0.0, "a boot packs the snow under it and nowhere else");
		Check(F.PrintAt(101.0, 200.0) == 0.0, "a boot in snow leaves no print in the mud");
		for (int I = 0; I < 2000; ++I) F.Refill(1.0 / 60.0, 0.05, 0.0);
		Check(F.PressAt(101.0, 200.0) < In * 0.5, "fresh snow fills the tracks in");
		F.Press(101.0, 200.0, 0.15, 0.055, 0.0, 0.85, 1);
		for (double X = 100.0; X < 200.0; X += 1.0) F.SetFocus(X, 200.0);
		Check(F.PrintAt(101.0, 200.0) == 0.0 && F.PrintAt(165.0, 200.0) == 0.0, "marks left behind are forgotten, none shows up 64 m on");
		F.SetDrift(10, 20, 1.7f, true);
		double D = 0.0;
		Check(F.DriftAt(5.2, 10.2, D) && std::fabs(D - 1.7) < 1e-6 && !F.DriftAt(5.2 + 64.0, 10.2, D), "a drift is read in its own cell only");
	}

	// --- Grip and drag ---
	SnowPatch Fresh{0.1, 0.0, 0.0, 1.0}, Deep{0.5, 0.0, 0.0, 1.0}, Iced{0.01, 0.0, 1.0, 1.0}, None{0.0, 0.0, 0.0, 1.0};
	Check(SnowMu(None, 0.0, 1.0) == 1.0 && SnowSoft(None, 0.0) == 0.0, "no snow: nothing changes");
	Check(SnowMu(Fresh, 0.0, 1.0) < 0.7 && SnowMu(Fresh, 1.0, 1.0) < SnowMu(Fresh, 0.0, 1.0), "snow loses grip, packed snow more");
	Check(SnowMu(Iced, 1.0, 1.0) < SnowMu(Fresh, 1.0, 1.0), "ice under thin snow is the worst");
	Check(SnowMu(Fresh, 0.0, 0.8) > SnowMu(Fresh, 0.0, 1.0) && SnowMu(Fresh, 0.0, 0.5) > SnowMu(Fresh, 0.0, 0.8), "a mud tread loses less, tracks less again");
	Check(SnowSoft(Deep, 0.0) > 0.4 && SnowSoft(Deep, 1.0) < SnowSoft(Deep, 0.0) && SnowSoft(Fresh, 0.0) < 0.15, "deep snow drags like soft ground, packed snow carries");
	SnowPatch Easy = Fresh, Hard = Fresh;
	Easy.Severity = SnowSeverity(EWeatherDifficulty::Settled);
	Hard.Severity = SnowSeverity(EWeatherDifficulty::Wet);
	Check(SnowMu(Easy, 0.0, 1.0) > SnowMu(Fresh, 0.0, 1.0) && SnowMu(Hard, 0.0, 1.0) < SnowMu(Fresh, 0.0, 1.0), "the difficulty sets how hard it is");
	FGroundSnow G;
	G.Depth[0] = 0.1;
	G.Depth[1] = 0.3;
	Check(std::fabs(G.At(60.0) - 0.2) < 1e-9 && G.At(-5.0) == 0.1 && G.Any(), "depth between the heights");

	// --- Seasons ---
	Check(Seasons().size() >= 4 && Seasons()[0].Month == 0, "the Season setting: Dead Iron's own first, then winter and the rest");

	std::printf("%s (%d failed)\n", Fails ? "FAILED" : "PASSED", Fails);
	return Fails ? 1 : 0;
}

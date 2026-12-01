// The front end's plain rules (Sim/Front/FrontRules): see SimTest/Front/CMakeLists.txt.
#include "simtest.h"

#include "Front/FrontRules.h"
#include "Weather/EstateWeather.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace DeadIronFront;
using namespace DeadIronSim;

int main()
{
	SIMTEST_SECTION("Day length");
	SIMTEST_NEAR(TimeScaleFor(30), 1.0, 1e-9, "Dead Iron's 30 minute day is the clock's own speed");
	SIMTEST_NEAR(TimeScaleFor(60), 0.5, 1e-9, "an hour's day runs at half speed");
	SIMTEST_NEAR(TimeScaleFor(1440), 30.0 / 1440.0, 1e-9, "a real day's length");
	for (int M : DayLengths()) SIMTEST_CHECK(DayMinutesFor(TimeScaleFor(M)) == M, "each day length comes back from its speed");
	SIMTEST_CHECK(DayMinutesFor(1.0) == DeadIronDayMinutes, "speed 1 shows as 30 minutes");
	SIMTEST_CHECK(DefaultDayMinutes == 1440, "the game's day is 24 real hours by default");
	SIMTEST_CHECK(std::find(DayLengths().begin(), DayLengths().end(), DefaultDayMinutes) != DayLengths().end(), "the default day length is one the slider offers");

	SIMTEST_SECTION("Dates");
	SIMTEST_CHECK(DayOfYear(2026, 9, 7) == 250, "7 September 2026 is the calendar's start day (250)");
	SIMTEST_CHECK(DayOfYear(2028, 3, 1) == 61, "1 March in a leap year is day 61");
	{
		int M = 0, D = 0;
		DateOf(2026, 250, M, D);
		SIMTEST_CHECK(M == 9 && D == 7, "day 250 of 2026 is 7 September");
		DateOf(2028, 366, M, D);
		SIMTEST_CHECK(M == 12 && D == 31, "day 366 of 2028 is 31 December");
	}
	SIMTEST_CHECK(DaysInMonth(2027, 2) == 28 && DaysInMonth(2028, 2) == 29, "February's days");
	SIMTEST_CHECK(DateText(2026, 250) == "7 September 2026", "date text");
	SIMTEST_CHECK(ClockText(14.5) == "14:30" && ClockText(23.999) == "00:00" && ClockText(-1.0) == "23:00", "clock text");

	SIMTEST_SECTION("Start date and hour as the weather's hours");
	const FEstateCalendar& C = EstateCalendar();
	SIMTEST_NEAR(HoursAt(C, C.StartYear, C.StartDay, C.StartHour), 0.0, 1e-9, "the calendar's start is hour 0");
	SIMTEST_NEAR(HoursAt(C, 2026, 251, 10.0), 24.0, 1e-9, "the next day at ten is 24 hours on");
	// Round trips through the weather's own clock, summer and winter, before and after the start.
	struct FCase { int Y, M, D; double H; };
	const FCase Cases[] = {{2026, 9, 7, 6.25}, {2026, 12, 25, 9.0}, {2027, 6, 21, 21.5}, {2026, 1, 15, 12.0}, {2030, 3, 31, 3.5}};
	for (const FCase& K : Cases)
	{
		const int Doy = DayOfYear(K.Y, K.M, K.D);
		FEstateClock Clock;
		Clock.Hours = HoursAt(C, K.Y, Doy, K.H);
		SIMTEST_CHECK(Clock.Year(C) == K.Y && Clock.DayOfYear(C) == Doy, ("the clock lands on " + DateText(K.Y, Doy)).c_str());
		SIMTEST_NEAR(Clock.Clock(C), K.H, 1e-6, ("at " + ClockText(K.H) + " local time").c_str());
	}
	SIMTEST_NEAR(HoursAt(C, 2027, DayOfYear(2027, 9, 7), 10.0), 365.0 * 24.0, 1e-9, "a year on is 365 days of hours");

	SIMTEST_SECTION("Weather presets");
	SIMTEST_CHECK(WeatherPresets().size() >= 8, "Dead Iron's dealing three ways, and six held skies");
	SIMTEST_CHECK(!WeatherPresets()[0].bHeld && std::string(WeatherPresets()[0].Key) == "changing", "the first is Dead Iron's own");
	SIMTEST_CHECK(WeatherPresetIndex("storm") > 0 && WeatherPresets()[WeatherPresetIndex("storm")].bStorm, "storm is a held thunderstorm");
	SIMTEST_CHECK(WeatherPresetIndex("nonsense") == 0, "an unknown key falls back to changing");
	for (size_t I = 0; I < WeatherPresets().size(); ++I)
		SIMTEST_CHECK(WeatherPresetIndex(WeatherPresets()[I].Key) == (int)I, "each preset's key finds it");
	{
		// A held sky set for HeldHours stays that kind a long way on.
		const FWeatherPreset& P = WeatherPresets()[WeatherPresetIndex("fog")];
		FWeatherState W = NewWeather(7u, P.Difficulty);
		W.Spells.clear();
		W.Spells.push_back(FSpell{P.Kind, W.Hours, W.Hours + HeldHours});
		StepWeather(W, 1e-6);
		for (int H = 0; H < 24 * 20; ++H) StepWeather(W, 1.0);
		SIMTEST_CHECK(WeatherNow(&W).Kind == EWeatherKind::Fog, "fog held for twenty days is still fog");
	}

	SIMTEST_SECTION("Saved games");
	SIMTEST_CHECK(NextGameNumber({}) == 1, "the first game is Game 1");
	SIMTEST_CHECK(NextGameNumber({1, 2, 5}) == 6, "after the highest, gaps left alone");

	SIMTEST_SECTION("Key binding clashes");
	std::vector<FBinding> B = {
		{"WalkForward", Foot, {"W", ""}},
		{"Throttle", Drive, {"W", "Up"}},
		{"Use", Foot, {"E", ""}},
		{"Drop", Foot, {"G", ""}},
		{"Help", Both, {"F1", ""}},
		{"Starter", Drive, {"E", ""}},
		{"Leave", Drive, {"F", ""}},
		{"Board", Foot, {"F", ""}},
	};
	SIMTEST_CHECK(Clash(B, 0).empty(), "W on foot and W driving don't clash");
	SIMTEST_CHECK(Clash(B, 2).empty(), "E on foot and E driving don't clash");
	B[3].Keys[0] = "E";
	SIMTEST_CHECK(Clash(B, 3) == "Use", "two on-foot actions on E clash");
	B[3].Keys[0] = "F1";
	SIMTEST_CHECK(Clash(B, 3) == "Help", "an on-foot key on Help's clashes (Help is both)");
	B[3].Keys[0] = "G";
	B[6].Keys[0] = "E";
	SIMTEST_CHECK(Clash(B, 6) == "Starter", "two driving actions on E clash");
	SIMTEST_CHECK(Clash(B, 6, {"Starter|Leave"}).empty(), "an allowed pair doesn't");
	SIMTEST_CHECK(Clash(B, 99).empty(), "no action, no clash");

	// Controller buttons go in as "padF:" (on foot) / "padD:" (driving) keys (Game/DIKeys.cpp), so
	// Help's on-foot D-pad up doesn't clash with Range's driving one, and LB combos are their own.
	{
		std::vector<FBinding> P = {
			{"Range", Drive, {"R", "", "padD:Gamepad_DPad_Up"}},
			{"Help", Both, {"F1", "", "padF:Gamepad_DPad_Up", "padD:Gamepad_Special_Right"}},
			{"HandUp", Drive, {"]", "", "padD:LB+Gamepad_DPad_Up"}},
			{"Work", Foot, {"LeftMouseButton", "", "padF:Gamepad_FaceButton_Bottom"}},
			{"Interact", Foot, {"E", "", "padF:Gamepad_FaceButton_Bottom"}},
		};
		SIMTEST_CHECK(Clash(P, 0).empty(), "a driving D-pad up and Help's on-foot one don't clash");
		SIMTEST_CHECK(Clash(P, 2).empty(), "LB + D-pad up is not D-pad up");
		SIMTEST_CHECK(Clash(P, 3) == "Interact", "two on-foot actions on A clash");
		SIMTEST_CHECK(Clash(P, 3, {"Work|Interact"}).empty(), "Dead Iron's Work and Interact may share A");
		P[2].Keys[2] = "padD:Gamepad_Special_Right";
		SIMTEST_CHECK(Clash(P, 2) == "Help", "a driving button on Help's driving one clashes");
	}

	return SimTest::Finish("front_test");
}

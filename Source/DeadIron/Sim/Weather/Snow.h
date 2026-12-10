// Cold and snow over the estate (Docs/Weather.md "Snow"): plain C++17, so SimTest checks it
// (SimTest/Weather/snow_test). A layer over Dead Iron's weather, never changing how its spells are
// dealt (its golden traces stay exact):
//
//  - the air's temperature from the calendar (Kintyre's coast: about 4.5 C in late January, 14.5 in
//    late July), the hour and the cloud, each spell's own chill (a hash of when it starts: cold snaps
//    more often in winter), and the height (6.5 C a kilometre colder up the hill);
//  - what falls is snow at or under 0.5 C, sleet to 2.5, rain over (Precip.h SnowShare): so it snows by
//    the calendar in winter and on the high ground whenever it is cold enough (the person's answer, 7 Dec);
//  - lying snow kept at five heights (0 to 480 m), building with the fall, settling, melting with warm
//    air, rain and sun; thaw turns it to slush, and slush freezing again to ice; its meltwater soaks the
//    ground and fills the burns;
//  - the sky's weather for a viewer at a height (ColdSky): air, the snow falling and lying, the words;
//  - a new game's season (the Season setting), as a start date.
#pragma once

#include "Weather/EstateWeather.h"
#include "Vehicle/SnowGround.h"

#include <vector>

namespace DeadIronSim
{
struct FSnowConfig
{
	double SeaMean = 9.5, SeaSwing = 5.0;   // the day's mean at sea level: 9.5 C +- 5 over the year
	int ColdestDay = 20;                    // 20 January
	double DayRangeClear = 4.0, DayRangeDull = 1.2;   // C either side of the day's mean (warmest at 15:00)
	double Lapse = 0.0065;                  // C colder each metre up
	double SnowPerMm = 0.7;                 // cm of snow from a mm of water
	double MeltPerDegree = 0.0015;          // m of snow a game hour for each degree over 0
	double MeltPerRain = 0.002;             // m a game hour for each mm/h of rain on snow (over 0 C)
	double MeltSun = 0.0006;                // m a game hour in full daylight (from -2 C)
	double Settle = 0.004;                  // the share it settles by each game hour
	double MostDepth = 1.2;                 // m
	double WaterShare = 0.15;               // of its depth, as water when it melts
	// Frost in the ground (game loop L5, Docs/Loop.md "Weather windows"): it goes in with the air under 0 C
	// (FrostIn a game hour for each degree under), slower under lying snow (half at InsulateDepth m), and
	// comes out with the air over 0 C and with rain on it.
	double FrostIn = 0.025, FrostOut = 0.05, FrostRain = 0.04, InsulateDepth = 0.12;
};
const FSnowConfig& SnowConfig();

// A spell's own chill (C, added to the season's air): a hash of when it starts, so the same on every
// machine; a cold snap (3 to 9 C colder) is likelier in winter. Rain-bearing spells are a little milder.
double SpellChill(const FSpell& S, int DayOfYear);
// The air (C) now at a height (m above OD).
double AirAt(const FWeatherState& W, const FEstateCalendar& C, double HeightM);
// The lying snow (m, before drifts) at a height now.
double SnowDepthAt(const FWeatherState& W, double HeightM);
// The lying snow as the ground takes it (every game minute), with the difficulty's severity.
FGroundSnow GroundSnowOf(const FWeatherState& W);
double SnowSeverity(EWeatherDifficulty D);

// Steps the lying snow, slush and ice on by Dh game hours (after StepWeather), and puts its meltwater
// into the ground's wetness and the burns' spate.
void StepSnow(FWeatherState& W, const FEstateCalendar& C, double Dh);

// The sky's weather for a viewer at a height (m above OD): the air, what falls split into rain and snow,
// the snow lying, the words and the visibility in snow.
void ColdSky(TorqueWeather::State& Sky, const FWeatherState& W, const FEstateCalendar& C, double HeightM);

// The Season setting (new games): a start date for each, or Dead Iron's own.
struct FSeason
{
	const char* Key;
	const char* Label;
	int Month, Day;   // 0, 0: Dead Iron's own (7 September)
};
const std::vector<FSeason>& Seasons();
} // namespace DeadIronSim

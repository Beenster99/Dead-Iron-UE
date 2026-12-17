// The estate's weather and its clock: Dead Iron's src/sim/weather.ts in plain C++17 (no Unreal types),
// so it runs in the game (ADIWeather, on the host) and in SimTest's estate_weather_test.
//
// What Dead Iron models (weather.ts, CONFIG.weather): rain falls on the whole estate alike, so the
// ground's wetness differs only by what lies over it. Two numbers are kept, open ground's and the
// forest floor's. Under the trees less rain reaches the ground (the canopy catches some) and it dries
// far more slowly. Each game hour:
//
//     wet += rain * soak * catch * (1 - wet)          (rain fills what is left to fill)
//     wet -= dry * (wet - driest) * (1 - cloud / 2)    (drying, slower under a grey sky)
//
// The burns run higher with hard rain (the spate, `Flood`) and fall back after. The weather is dealt
// ahead as a run of spells from a random number kept in the state (mulberry32, exactly Dead Iron's), so
// a joined player's forecast is the host's and the forecast is true.
//
// What Dead Iron UE adds (Docs/Weather.md):
//  - the clock on a calendar, and the real sun and moon over Saddell (TorqueSky::SunAt, TorqueNight);
//  - each spell's full weather for the sky (cloud layers, rain in mm an hour, wind, visibility, how
//    unstable the air is), so torque-shed-ue's sky model (Torque/SkyModel.h) draws it: SkyWeather();
//  - some heavy rain is a thunderstorm, chosen by a hash of when the spell starts (never the random
//    stream, so Dead Iron's spells are dealt exactly as Dead Iron deals them).
#pragma once

#include "Torque/WeatherModel.h"
#include "WeatherField.h"

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
// Dead Iron's kinds of weather, in CONFIG.weather.kinds' order (the order spells are dealt in).
enum class EWeatherKind : uint8_t { Dry = 0, Showers, Steady, Heavy, Fog, Count };
enum class EWeatherDifficulty : uint8_t { Settled = 0, Changeable, Wet, Count };

const char* WeatherKey(EWeatherKind K);        // "dry", "showers", ...
const char* WeatherLabel(EWeatherKind K);      // "steady rain"
const char* DifficultyKey(EWeatherDifficulty D);
bool WeatherFromKey(const std::string& Key, EWeatherKind& Out);
bool DifficultyFromKey(const std::string& Key, EWeatherDifficulty& Out);

// CONFIG.weather, as Dead Iron has it.
struct FWeatherKindDef
{
	double Rain = 0.0, Cloud = 0.0, Fog = 0.0;   // 0..1 each
	double HoursLo = 1.0, HoursHi = 2.0;         // how long a spell lasts, game hours
	double Burst = 0.0, Period = 0.0;            // a shower's bursts: on for Burst of each Period hours (0: steady)
};
struct FWeatherConfig
{
	FWeatherKindDef Kinds[(int)EWeatherKind::Count] = {
		/* dry */     {0.0, 0.15, 0.0, 3.0, 8.0, 0.0, 0.0},
		/* showers */ {0.75, 0.55, 0.0, 2.0, 5.0, 0.4, 0.7},
		/* steady */  {0.45, 0.85, 0.25, 2.0, 6.0, 0.0, 0.0},
		/* heavy */   {1.0, 1.0, 0.4, 1.5, 4.0, 0.0, 0.0},
		/* fog */     {0.0, 0.7, 1.0, 1.5, 4.0, 0.0, 0.0},
	};
	// The chance of each kind, by difficulty (dry, showers, steady, heavy, fog).
	double Weights[(int)EWeatherDifficulty::Count][(int)EWeatherKind::Count] = {
		/* settled */    {6.0, 2.0, 0.6, 0.2, 1.0},
		/* changeable */ {3.0, 3.0, 1.5, 0.8, 1.0},
		/* wet */        {1.2, 3.0, 3.0, 2.2, 1.0},
	};
	// The ground: wetness as the map was made, how fast rain soaks in, the canopy's share, drying.
	double Normal = 0.35, Soak = 0.4, Catch = 0.55, DryOpen = 0.07, DryForest = 0.028, Driest = 0.08;
	// The spate: metres the burns rise at full flood, how fast hard rain fills it, how fast it falls,
	// how much wider (metres) the burns run when up at all.
	double FloodRise = 0.5, FloodFill = 0.45, FloodFall = 0.3, FloodWiden = 2.5;
	// Game hours of spells dealt ahead (the forecast's reach).
	double Forecast = 14.0;
};
const FWeatherConfig& WeatherConfig();

struct FSpell
{
	EWeatherKind Kind = EWeatherKind::Dry;
	double From = 0.0, To = 0.0;   // game hours since the weather began
};

// The weather's whole state: plain numbers, all of it sent to every player.
struct FWeatherState
{
	EWeatherDifficulty Difficulty = EWeatherDifficulty::Changeable;
	double Hours = 0.0;            // game hours since the weather began
	uint32_t Rng = 0;              // mulberry32's state, for the spells still to be dealt
	std::vector<FSpell> Spells;    // from now on (the first is the one now)
	double Open = 0.35, Forest = 0.35;   // wetness, 0 bone dry .. 1 waterlogged
	double Flood = 0.0;            // 0 as designed .. 1 full spate
	// (Dead Iron UE, Sim/Weather/Snow.h: never read by Dead Iron's own rules) the lying snow at 0, 120, 240,
	// 360 and 480 m above OD (m), thawing to slush and refrozen to ice (0..1), and a held chill (C, a
	// preset's or a test's cold, added to the air).
	double Snow[5] = {0.0, 0.0, 0.0, 0.0, 0.0};
	double Slush = 0.0, Ice = 0.0, Chill = 0.0;
	// (Dead Iron UE, Snow.h: game loop L5) frost in the ground at the same five heights, 0 thawed .. 1 frozen
	// hard enough to carry a truck over soft ground.
	double Frost[5] = {0.0, 0.0, 0.0, 0.0, 0.0};
	// [L5] (Dead Iron UE, WeatherRecords.h: never read by Dead Iron's own rules) Where the weather comes from
	// (FrontRules EWeatherSourceKind: 0 made up, 1 the place's records, 2 live), the save's offset into the
	// record years, and the air at sea level the records or the live feed give now (C; below -100: none, the
	// snow's made-up climate then).
	int Source = 0;
	int RecordYear = 0;
	double AirSea = -999.0;
};

// The weather as it lies over everything now (weather.ts weatherNow).
struct FWeatherNow
{
	EWeatherKind Kind = EWeatherKind::Dry;
	double Rain = 0.0, Cloud = 0.0, Fog = 0.0;   // 0..1, a shower's bursts included
	double Open = 0.35, Forest = 0.35, Flood = 0.0;
	// (added) the next spell and how far into the blend toward it (0..1, over the spell's last half hour)
	EWeatherKind Next = EWeatherKind::Dry;
	double Blend = 0.0;
};

// One step of mulberry32 (Dead Iron's): the next state, and a number 0..1.
double Mulberry32(uint32_t& State);

// A new game's weather from a seed: the first spell dry unless First says otherwise.
FWeatherState NewWeather(uint32_t Seed, EWeatherDifficulty Difficulty = EWeatherDifficulty::Changeable, EWeatherKind First = EWeatherKind::Dry);
// What the weather is now (with no state: a dry day at the normal wetness).
FWeatherNow WeatherNow(const FWeatherState* W);
// Steps the weather and the ground's wetness on by Dh game hours.
void StepWeather(FWeatherState& W, double Dh);
// The rain in a spell of this kind at game hour H (a shower's bursts with soft edges).
double RainIn(EWeatherKind Kind, double H);
// The spell at game hour H (the last dealt if past them all); nullptr with none.
const FSpell* SpellAt(const FWeatherState& W, double H);

// Softness as the weather has left it (weather.ts wetSoftness): see FEstateGround::WetSoftness, the
// same rule, which the map's ground uses. Here for the tests and anything without a ground.
double WetSoftness(double S0, double Wet, int Surface);

// The forecast (weather.ts forecast, forecastCard): the spells in the next Forecast hours, at the clock's hours.
struct FForecastLine
{
	EWeatherKind Kind = EWeatherKind::Dry;
	double At = 0.0;      // the clock's hour it starts at
	double Hours = 0.0;   // how long (from now, for the one now)
	bool bNow = false;
};
std::vector<FForecastLine> Forecast(const FWeatherState& W, double Clock);
std::string GroundWords(double Wet);   // "as usual", "very wet"
std::string FloodWords(double Flood);  // "up a little", "in spate"
struct FForecastCard
{
	std::vector<std::pair<std::string, std::string>> Lines;   // text, note
	std::string Summary;
};
FForecastCard ForecastCard(const FWeatherState& W, double Clock);

// The weather's wetness as a look for the materials (MPC_Weather): 0 dry .. 1 soaked, from a wetness.
double WetLookOf(double Wet);
// Standing water 0..1 from open ground's wetness (none at the normal wetness, the low spots fill as it soaks).
double PuddlesOf(double Wet);

// --- The clock, the calendar and the sky (Dead Iron UE) -------------------------------------------------

// The estate's place and calendar: Saddell, Kintyre. A game starts on StartDay of StartYear at the
// clock's StartHour (local time: British Summer Time from late March to late October), and a game day
// lasts DaySeconds real seconds (Dead Iron's CONFIG.day.length: 30 minutes).
struct FEstateCalendar
{
	double Lat = 55.53, Lon = -5.55;   // the field's middle (BNG 174000, 632000)
	int StartYear = 2026;
	int StartDay = 250;                // 7 September: sunrise about 06:40, sunset 20:00 BST, noon sun 40 degrees
	double StartHour = 10.0;           // Dead Iron's CONFIG.day.start
	double DaySeconds = 1800.0;        // Dead Iron's CONFIG.day.length
};
const FEstateCalendar& EstateCalendar();

struct FEstateClock
{
	double Hours = 0.0;   // game hours since the game began (the weather's own Hours)
	// The clock's hour (0..24), the day of the year, the year.
	double Clock(const FEstateCalendar& C) const;
	int DayOfYear(const FEstateCalendar& C) const;
	int Year(const FEstateCalendar& C) const;
	// Seconds since 1970 (UTC) for the sky's clock (the moon, the stars).
	double Unix(const FEstateCalendar& C) const;
	// Solar time (hours, 12 noon) at the field's middle.
	double SolarHours(const FEstateCalendar& C) const;
	// Game hours per real second.
	static double Rate(const FEstateCalendar& C) { return 24.0 / C.DaySeconds; }
};
// Whether British Summer Time is on, for a day of the year (from the last Sunday in March to the last in October).
bool BritishSummerTime(int Year, int DayOfYear);
// Seconds since 1970 (UTC) at midnight UTC on a day of a year.
double UnixOfDay(int Year, int DayOfYear);

// The sun over the estate now: its height and bearing (degrees from north, clockwise).
void EstateSun(const FEstateClock& Clock, const FEstateCalendar& C, double& Elevation, double& Bearing);

// The full weather now for the sky (torque-shed-ue's TorqueWeather::State): each spell's own sky
// (west-coast Scottish numbers, Docs/Weather.md), blended into the next as Dead Iron blends its
// numbers, with the shower bursts' rain, the ground's wetness and the time of day's air.
TorqueWeather::State SkyWeather(const FWeatherState& W, const FEstateClock& Clock, const FEstateCalendar& C);
// The sky of one spell (H: the game hour it is for, for a shower's bursts; Night 0..1 for the air).
TorqueWeather::State SpellSky(const FSpell& S, double H, double Night);
// [L4] The spells as the weather field's regime (WeatherField.h): the region's weather at game hour H (any
// hour the spells reach; before the first, the first). A shower spell's rain is its bursts' mean, and it is
// all showers (the field makes them real clouds); a thunderstorm spell is part showers (storm cells in the
// rain); steady and heavy rain fall from a front. Blended into the next spell over its last half hour.
FRegime SpellRegime(const FWeatherState& W, double H);
// Whether a heavy spell starting at this game hour is a thunderstorm (a hash, about a third of them).
bool IsThunderSpell(const FSpell& S);

// The broadleaves' season for the trees' materials (MPC_Weather LeafFresh, LeafTurn, LeafDrop, as
// torque-shed-ue's M_Tree reads them), by the day of the year in the west of Scotland: spring's paler
// green from late April into June, the turn from mid September, the leaves down from late October to
// late April. Each 0..1, eased across its weeks (never a switch).
struct FLeafSeason
{
	double Fresh = 0.0, Turn = 0.0, Drop = 0.0;
};
FLeafSeason LeafSeason(int DayOfYear);
} // namespace DeadIronSim

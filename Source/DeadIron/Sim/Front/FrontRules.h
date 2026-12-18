// The front end's rules that need no Unreal: the Gameplay settings' choices (day lengths, weather
// presets, the date and time a game starts at), how saved games are numbered, and when two key
// bindings clash. Plain C++17, so SimTest checks them (SimTest/Front). Docs/Menus.md.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Weather/EstateWeather.h"

namespace DeadIronFront
{
// --- Gameplay: time --------------------------------------------------------------------------------

// Real minutes a whole game day lasts, as the Day length row offers them (Dead Iron's own is 30).
const std::vector<int>& DayLengths();
constexpr int DeadIronDayMinutes = 30;
// The game's own default: a real day, 24 hours (the person's choice, 1 Dec 2026).
constexpr int DefaultDayMinutes = 1440;
// The weather clock's speed for a day length (ADIWeather::SetTimeScale: 1 is Dead Iron's 30 minutes).
double TimeScaleFor(int DayMinutes);
// The nearest offered day length to a time scale (for showing a running game's).
int DayMinutesFor(double TimeScale);

// Game hours since the calendar's start (DeadIronSim::FEstateCalendar: 7 Sept 2026, 10:00) of a local
// date and hour at Saddell, as the weather's clock counts them. Negative before the start.
double HoursAt(const DeadIronSim::FEstateCalendar& C, int Year, int DayOfYear, double LocalHour);
// The day of the year of a date (Month 1..12, Day 1..31), and back.
int DayOfYear(int Year, int Month, int Day);
void DateOf(int Year, int DayOfYear, int& Month, int& Day);
int DaysInMonth(int Year, int Month);
bool IsLeap(int Year);
// "7 September 2026".
std::string DateText(int Year, int DayOfYear);
// "14:30".
std::string ClockText(double Hour);

// --- Gameplay: weather -----------------------------------------------------------------------------

// The Weather row: Dead Iron's own dealing (each with its kind of autumn), or one sky held.
struct FWeatherPreset
{
	const char* Key;     // saved in the settings: "changing", "dry", ...
	const char* Label;   // shown in the row
	const char* Hint;
	bool bHeld;          // a held sky (false: Dead Iron deals the spells)
	DeadIronSim::EWeatherKind Kind;
	bool bStorm;         // a held heavy spell that is a thunderstorm
	DeadIronSim::EWeatherDifficulty Difficulty;   // the dealing's (for the changing ones)
	double Chill = 0.0;  // C off the air (the snow presets: cold enough to snow whatever the date)
	// [L5] Where the weather comes from: 0 Dead Iron's made-up dealing (and the held skies), 1 the map place's
	// real weather records (Docs/Weather.md "Real weather records"), 2 the live weather there now.
	int Source = 0;
};
enum EWeatherSourceKind { WeatherMadeUp = 0, WeatherRecords = 1, WeatherLive = 2 };
const std::vector<FWeatherPreset>& WeatherPresets();
// The preset with this key, or the first (Dead Iron's changeable weather).
int WeatherPresetIndex(const std::string& Key);
// How long a held sky is set for, game hours: a year, so it never runs out in a session.
constexpr double HeldHours = 24.0 * 365.0;

// --- Saved games -----------------------------------------------------------------------------------

// The number for a new game: one more than the highest in use (Game 1, Game 2...), as Torque Shed numbers.
int NextGameNumber(const std::vector<int>& InUse);

// --- Key bindings ----------------------------------------------------------------------------------

// Where an action is used: on foot, driving, or both. Two actions clash when they share a key and a place.
enum EWhere : uint8_t { Foot = 1, Drive = 2, Both = Foot | Drive };
struct FBinding
{
	std::string Id;
	uint8_t Where = Foot;
	std::vector<std::string> Keys;   // key names, "" for an empty slot
};
// The first other action (its Id) that shares one of this one's keys in a place both are used, or "".
// Pairs that are meant to share a key (Allowed: "IdA|IdB" either way round) never clash.
std::string Clash(const std::vector<FBinding>& All, size_t Index, const std::vector<std::string>& Allowed = {});
} // namespace DeadIronFront

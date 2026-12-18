// Real weather records for a map's place (lighting plan L5, Docs/Weather.md "Real weather records"). Plain
// C++17: the game (ADIWeather) and SimTest's weather_records_test read the same file the same way.
//
// <pack>/Weather/records.bin (Tools/mapbaker/fetch_records.py; the map baker makes one for every baked map):
// hourly ERA5 reanalysis for the place, by default 1975 to 1989 (the game's era). The game plays them along
// its calendar: a game date is a record year's same date and hour (the game's years walk through the
// record years in turn, from an offset the save keeps), so the weather is that place's real weather, hour by
// hour, with its real temperatures and winds, its settled weeks and its stormy ones.
//
// From the records come:
//  - the regime the weather field lays over the map (WeatherField.h), hour by hour, eased between hours;
//  - Dead Iron's spells (dry, showers, steady, heavy, fog) for the hours ahead, so the forecast card, the
//    ground's wetness, the burns and everything else that reads spells work as before, and the forecast is true;
//  - the air's temperature at sea level (the snow's AirAt takes it over the made-up climate).
// Showers aren't in the records (they are smaller than its 30 km squares): an hour's rain is showers when the
// low cloud is broken under it, or it comes and goes hour to hour, or the air is cold over a warm summer's day.
#pragma once

#include "Torque/WeatherModel.h"
#include "WeatherField.h"
#include "EstateWeather.h"

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct FRecordHour
{
	double Low = 0.0, Mid = 0.0, High = 0.0;   // cover 0..1
	double Precip = 0.0, SnowWater = 0.0;      // mm in the hour
	double Air = 10.0, Dew = 8.0;              // C at 2 m
	double U10 = 0.0, V10 = 0.0, U100 = 0.0, V100 = 0.0;   // m/s toward east, north
	double Gust = 8.0;                         // m/s
	double Pressure = 1013.0;                  // hPa at sea level
};

class FWeatherRecords
{
public:
	bool Load(const std::string& Path, std::string* Error = nullptr);
	bool LoadBytes(const std::vector<uint8_t>& Bytes, std::string* Error = nullptr);
	// [L5 live] A short run of hours from the live feed (Open-Meteo's past day and next two), the first at
	// BaseUnix (seconds since 1970, UTC, on the hour). IndexForUnix then finds a real moment in them.
	void FromHours(double BaseUnix, const std::vector<FRecordHour>& InHours);
	double IndexForUnix(double Unix) const { return (Unix - Base) / 3600.0; }
	double BaseUnix() const { return Base; }
	// The hours as stored (int16 a value: for sending the live run to joined players) and back.
	const std::vector<int16_t>& Raw16() const { return Data; }
	void FromRaw16(double BaseUnix, const std::vector<int16_t>& InData);
	bool Valid() const { return Hours > 0; }
	int FirstYear() const { return First; }
	int Years() const { return YearCount; }
	double Lat() const { return PlaceLat; }
	double Lon() const { return PlaceLon; }
	size_t HourCount() const { return Hours; }

	// One hour of the records (Index from 1 January of the first year, 00:00 UTC), clamped into them.
	FRecordHour At(int64_t Index) const;
	// The hour of the records for a game moment: seconds since 1970 (UTC) of the game's clock, and the
	// save's year offset (0..). Fractional: between two record hours.
	double IndexFor(double GameUnix, int YearOffset) const;
	// Eased between the two hours either side.
	FRecordHour AtIndex(double Index) const;

	// The regime for the weather field at a record index (the sky model's State, and how showery).
	FRegime RegimeAt(double Index) const;
	// Dead Iron's kind of weather for an hour (dry, showers, steady, heavy, fog), and whether its rain is a
	// thunderstorm.
	EWeatherKind KindAt(double Index, bool* bStorm = nullptr) const;
	// Spells from game hour FromH to ToH (the forecast's reach), runs of one kind (at least an hour each).
	// IndexAtH: the record index for a game hour.
	std::vector<FSpell> Spells(double FromH, double ToH, const std::function<double(double)>& IndexAtH) const;

	// The share of hours in a month (1..12) that are dry, cloudy (dry under 6/8 or more), wet, stormy: for the
	// realism check (a game month of weather against the records).
	struct FMonthMix { double Dry = 0.0, Cloudy = 0.0, Wet = 0.0, Stormy = 0.0; };
	FMonthMix MonthMix(int Month) const;

private:
	int First = 0, YearCount = 0;
	double PlaceLat = 0.0, PlaceLon = 0.0;
	size_t Hours = 0;
	int VarCount = 0;
	double Base = 0.0;
	std::vector<int16_t> Data;
	double Raw(int64_t Index, int Var, double Fallback) const;
	double Showery(double Index) const;
};
} // namespace DeadIronSim

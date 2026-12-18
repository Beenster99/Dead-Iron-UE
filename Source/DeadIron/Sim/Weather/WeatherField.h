// One weather over the whole map (lighting plan L4, 17 Dec 2026, Docs/Weather.md "The weather field"):
// the single source of truth for where it is cloudy and where it rains. Plain C++17, no Unreal types, so it
// runs in the game (ADIWeather, on every machine alike) and in SimTest's weather_field_test.
//
// Before this the rain and the clouds came from two places: a showery spell switched rain on over the whole
// map in bursts, and the sky drew its own clouds, so it often rained out of a gap of blue sky (the person,
// 17 Dec: "There is often rain on a beautiful blue sky day"). Now:
//
//  - A REGIME says what the weather over the region is doing hour by hour, as an area mean: the cloud in
//    each layer, the rain, the wind, how showery. It comes from Dead Iron's spells, or from real weather
//    records for the map's place (WeatherRecords.h), or from the live feed. It knows the hours ahead.
//  - The FIELD lays that over the ground. Weather comes from upwind, so a place upwind is shown the regime
//    a little later in its day (fronts sweep across: the rain arrives along a line, and cloud thickens from
//    the high wisps down before it). Showers are real clouds: cells born at hashed places and times, carried
//    on the wind, growing, raining from their cores and dying, so many and so heavy that the area's rain
//    matches the regime's.
//  - Rain falls only under closed cloud. Wherever the field rains, its low cover is at least ClosedCover (the
//    cloud material's closed sheet), so the sky drawn over a raining place is never open. weather_field_test
//    and the game's -DISkyRainTest check it.
//
// Two clocks: the regime runs on game hours (the calendar); the showers' lives and drift run on "sky
// seconds", the game hours as seconds of a normal-length day (game hours / 24 * 1800), so clouds move at the
// real wind's speed in a normal day and everything follows from the saved weather (no extra state).
#pragma once

#include "Torque/WeatherModel.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace DeadIronSim
{
// The region's weather for a moment: the area mean, as the sky model's State (cloud layers, rain mm/h,
// wind and so on), and how much of its rain is showers (0 all steady frontal rain .. 1 all showers).
struct FRegime
{
	TorqueWeather::State S;
	double Showery = 0.0;
};

// Where the regime comes from: the region's weather at any game hour (past and future: the field looks a
// few hours either way for fronts and the cloud ahead of them).
using FRegimeAt = std::function<FRegime(double GameHours)>;

struct FFieldLooks
{
	// How fast the regime sweeps across the ground, km a game hour. (A game hour is 75 real seconds in the
	// normal 30-minute day: 6 km an hour sweeps a front across at about 80 m/s on screen, and a place 45 km
	// upwind is shown the weather 7.5 game hours on, inside the spells dealt ahead.)
	double FrontKmPerHour = 6.0;
	double ClosedCover = 0.95;        // the low cover under rain (M_DICloud's closed sheet starts at 0.85, full at 0.92)
	double RainFloor = 0.05;          // mm/h: less than this is no rain
	// Showers.
	// (A shower lives 1.5 to 4 game hours, its life as fast as the day's sun, but drifts at the real wind's
	// speed: on screen it builds, rains and dies in two to five minutes while moving as a real one does.)
	double CellSlotS = 15.0;          // sky seconds between births
	int CellsPerSlot = 32;            // places a cell can be born in a slot (over the whole domain)
	double CellDomainM = 140000.0;    // the square they are born in (round the map's middle)
	double CellLifeLoS = 110.0, CellLifeHiS = 300.0;      // a shower's life, sky seconds
	double CellRadiusLoM = 3800.0, CellRadiusHiM = 10000.0;  // its cloud's radius (the rain under it: x CellCoreShare x CellRainShare)
	double CellCoreShare = 0.55;      // of its radius that rains
	double CellRainLo = 3.0, CellRainHi = 14.0;   // mm/h at its heaviest, by CAPE (0 .. 1500 J/kg)
	double CellRainShare = 0.65;      // rain falls inside this share of the closed core's radius
	double CellCapeLeast = 300.0;     // a shower's cloud is a heaped tower however stable the day
	double StormCape = 1000.0;        // a cell this unstable is a thunderstorm
	double ShowerAreaMost = 0.35;     // the most of the land under rain at once in showers
	// Fronts: cloud ahead of rain (hours ahead it shows, and how much).
	double HighLeadH = 3.0, HighLead = 0.85;
	double MidLeadH = 1.5, MidLead = 0.9;
	// Steady rain's own patchiness (heavier and lighter bands carried on the wind), 0 even .. 1.
	double StratiformPatch = 0.6;
	double PatchSizeM = 18000.0;
};

// A shower now.
struct FShowerCell
{
	double East = 0.0, North = 0.0;   // metres from the map's middle (X east, north up)
	double RadiusM = 0.0;             // its cloud
	double Rain = 0.0;                // mm/h at its core now
	double Strength = 0.0;            // 0 .. 1 through its life (grows, holds, dies)
	double Cape = 0.0;
	bool bStorm = false;
};

class FWeatherField
{
public:
	explicit FWeatherField(uint32_t InSeed = 1u, FFieldLooks InLooks = FFieldLooks()) : Seed(InSeed), L(InLooks) {}
	void SetSeed(uint32_t InSeed) { Seed = InSeed; }
	uint32_t GetSeed() const { return Seed; }
	const FFieldLooks& Looks() const { return L; }
	FFieldLooks& MutableLooks() { return L; }

	// Sky seconds for a game hour (a normal day's 1800 s to 24 game hours).
	static double SkySeconds(double GameHours) { return GameHours * 75.0; }

	// The showers alive at game hour H.
	std::vector<FShowerCell> Cells(const FRegimeAt& Regime, double H) const;
	// The weather at a place (metres east and north of the map's middle) at game hour H. Cells: the
	// showers at H (from Cells; pass them when asking many places at once).
	TorqueWeather::State At(const FRegimeAt& Regime, double East, double North, double H, const std::vector<FShowerCell>& CellsNow) const;
	TorqueWeather::State At(const FRegimeAt& Regime, double East, double North, double H) const { return At(Regime, East, North, H, Cells(Regime, H)); }
	// The area's rain now (mm/h, the mean over a square Side metres round the middle): what the ground
	// of a whole map takes.
	double MeanRain(const FRegimeAt& Regime, double H, double SideM, int Samples = 24) const;

	// A grid of the field for the sky's weather map, rain shafts and storms (TorqueSky::MapGrids): N x N
	// points StepM apart round (CentreE, CentreN), the grid's place on the Earth from the map's middle's.
	TorqueWeather::Grid Paint(const FRegimeAt& Regime, double H, double CentreE, double CentreN, int N, double StepM,
		double MiddleLat, double MiddleLon, const std::vector<FShowerCell>& CellsNow) const;

	// How far a place is "upwind" (metres toward where the wind comes from): it is shown the regime that
	// many metres / front speed later.
	double LocalHour(const FRegime& Now, double East, double North, double H) const;

private:
	uint32_t Seed;
	FFieldLooks L;
};

// The regime from a TorqueWeather State alone (a held preset, a recorded day): how showery from its CAPE
// and cover (rain under broken low cloud is showers).
double ShowerinessOf(const TorqueWeather::State& S);
} // namespace DeadIronSim
